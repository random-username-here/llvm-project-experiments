import { h, render } from "https://cdn.jsdelivr.net/npm/preact@10.29.4/+esm"
import { useState, useRef, useEffect, useLayoutEffect } from "https://cdn.jsdelivr.net/npm/preact@10.29.4/hooks/+esm"
import htm from "https://cdn.jsdelivr.net/npm/htm@3.1.1/+esm"
import ELK from "https://cdn.jsdelivr.net/npm/elkjs@0.11.1/+esm"

const html = htm.bind(h);
const elk = new ELK();
const svgNS = "http://www.w3.org/2000/svg";

// Graph options

const DATA_OPTS = {
    cls: "data",
    layoutOptions: {
        "elk.layered.priority.direction": "0", 
        "elk.layered.priority.straightness": "0", 
    }
};

const CALL_OPTS = {
    cls: "call",
    layoutOptions: {
        "elk.layered.priority.direction": "0", 
        "elk.layered.priority.straightness": "0", 
    }
};

const FLOW_OPTS = {
    cls: "flow",
    layoutOptions: {
        "elk.layered.priority.direction": "1000", 
        "elk.layered.priority.straightness": "1000"
    }
};

const GLOBAL_OPTS = {
    "elk.hierarchyHandling": "INCLUDE_CHILDREN",
    "elk.algorithm": "layered",
    "elk.json.edgeCoords": "ROOT",
    "elk.json.shapeCoords": "ROOT",
    "elk.direction": "DOWN",
    "elk.layered.nodePlacement.favorStraightEdges": "true",
};
const NODE_OPTS = {
    "nodeLabels.placement": "INSIDE H_CENTER V_TOP",
    "elk.nodeSize.constraints": "NODE_LABELS",
    "elk.nodeLabels.padding": "[top=7,bottom=7,left=10,right=10]",
    "elk.padding": "[top=7,bottom=7,left=10,right=10]",
    "elk.edgeRouting": "POLYLINE"
};

/**
 * Build graph, given some set of wanted functions
 */
function buildGraph(funcs, opts, origFile) {
    let edges = [];
    let nextId = 0;
    const newId = () => "id" + (nextId++);

    // basic demangling for tooltips when hovering
    const demangingMap = new Map();
    for (let mod of origFile.modules) {
        for (let func of mod.functions)
            demangingMap.set(func.name, func.demangled);
    }

    const byId = new Map();
    for (let mod of origFile.modules) {
        for (let func of mod.functions) {
            byId.set(func.id, func);
            for (let block of func.blocks ?? []) {
                byId.set(block.id, block);
                for (let instr of block.instructions) {
                    byId.set(instr.id, instr);
                }
            }
        }
    }

    // a table of values, or just sorted values, or nothing
    // for args & instrs
    function valuesUI(values) {
        let view = html``;
        if (values.length) {
            if (opts.view == "table") {
                view = html`
                <div class="vals">
                    <table>
                        <tr><th>Time</th><th>Value</th></tr>
                        ${values.map(i => html`<tr>
                            <td><code>${i.time}</code></td>
                            <td><code class="t-num">${i.value}</code></td>
                        </tr>`)}
                    </table>
                </div>`;
            } else if (opts.view == "list") {
                const vals = [... new Set(values.map(i => i.value))];
                vals.sort((a, b) => parseInt(a) - parseInt(b));
                view = html`
                <div class="vals">
                    <pre><span class="t-num">${vals.map(v => html`${v} `)}</span></pre>
                </div>`;
            }
        }
        return view;
    }

    function buildIR(func, blk, instr) {
        if (
            (instr.instName != "alloca" || opts.showAlloca) &&
            (!instr.vreg.startsWith("this") || opts.showThis)
        ) { 
            // alloca"s are used everywhere, and are usually not interesting
            for (const to of instr.uses) {
                edges.push({
                    id: newId(),
                    sources: ["i" + instr.id],
                    targets: ["i" + to],
                    ...DATA_OPTS
                });
            }
        }

        // do some syntax highlighting
        const toks = instr.repr.split(/(\s+|[,\(\)])/).filter(i => i).map((i, idx, all) => {
            let cls = "", title="";
            if (i[0] == "%") cls = "t-vreg";
            else if (i[0] == "@") {
                cls = "t-global";
                if (demangingMap.has(i.substr(1)))
                    title = demangingMap.get(i.substr(1));
            } else if (/^\d+$/.test(i)) cls = "t-num";
            else if (/^i\d+|ptr$/.test(i)) cls = "t-type";
            else if (i.length == 1 && "=,()".indexOf(i) != -1) cls = "t-op";
            else if (idx == 0 || (all[idx-1].trim() == "" && all[idx-2] == "=")) cls = "t-instr";
            return html`<span class=${cls} title=${title}>${i}</span>`
        });

        return {
            id: "i" + instr.id,
            node: html`
                <div class="instr-card">
                    <code class="source">${toks}</code>
                    ${valuesUI(instr.vals)}
                </code>`,
            cls: "instruction" + (blk.enteredAt.length ? "" : " dead"),
        };
    }

    function buildBlock(func, blk) {
        const instrs = blk.instructions;
        console.log(instrs)
        for (let i = 1; i < instrs.length; ++i) {
            edges.push({
                id: newId(),
                sources: ["i" + instrs[i-1].id],
                targets: ["i" + instrs[i].id],
                ...FLOW_OPTS
            });
        }
        for (let i of blk.uses) {
            edges.push({
                id: newId(),
                sources: ["i" + i],
                targets: ["i" + instrs[0].id],
                ...FLOW_OPTS
            });
        }
        return {
            id: "b" + blk.id,
            node: html`Block <code><span class="t-vreg">%${blk.name}</span></code>`,
            children: instrs.map(i => buildIR(func, blk, i)),
            cls: "block",
        }
    }

    let referencedCallers = new Set();

    function buildFunc(func) {
        const args = func.args.map(arg => {
            for (let i of arg.uses) {
                edges.push({
                    id: newId(),
                    sources: ["a" + arg.id],
                    targets: ["i" + i],
                    ...DATA_OPTS
                });
            } 
            return {
                id: "a" + arg.id,
                node: html`
                <div class="instr-card">
                    <code class="source"><span class="t-vreg">%${arg.name}</span></code>
                    ${valuesUI(arg.vals)}
                </div>
                `,
                cls: "arg"
            };
        });
        if (opts.interfunc) {
            for (let i of func.runs) {
                const isDrawn = i.callerFunction && [...funcs].some(f => f.name == i.callerFunction)
                const src = byId.get(i.caller);
                if (isDrawn) {
                    edges.push({
                        id: newId(),
                        sources: ["i" + src.id],
                        targets: ["f" + func.name],
                        ...CALL_OPTS
                    });
                    for (let i = 0; i < func.args.length; ++i) {
                        if (src.instArgs[i] === null) continue;
                        edges.push({
                            id: newId(),
                            sources: ["i" + src.instArgs[i]],
                            targets: ["a" + func.args[i].id],
                            ...DATA_OPTS
                        });
                    }
                } else {
                    referencedCallers.add(i.callerFunction);
                    edges.push({
                        id: newId(),
                        sources: [i.callerFunction ? "f" + i.callerFunction : "unknown"],
                        targets: ["f" + func.name],
                        ...CALL_OPTS
                    });
                }
            }
        }
        return {
            id: "f" + func.name,
            node: html`<code>${func.demangled}</code> (mangled to <i><code>${func.name}</code></i>)`,
            children: [...(func.blocks ?? []).map(blk => buildBlock(func, blk)), ...args],
            cls: "function",
        };
    }

    const nodes = [...funcs].map(func => buildFunc(func));
    for (let c of referencedCallers) {
        nodes.push({
            id: c ? "f" + c : "unknown",
            node: c ? html`<code>${c}</code>` : html`(unknown source)`,
            cls: "function"
        })
    }

    if (opts.dedup) {
        let edgeSet = new Set();
        edges = edges.filter(i => {
            const hash = i.sources[0] + '\n' + i.targets[0] + '\n' + i.cls;
            if (edgeSet.has(hash)) return false;
            edgeSet.add(hash);
            return true;
        });
    }

    return {
        id: "root",
        children: nodes,
        edges
    };
}

/**
 * A graph renderer.
 */
function FuncView({ funcs, opts, allData }) {
    const boxRefs = useRef({});
    const labelRefs = useRef({});
    const svgRef = useRef(null);

    function collectNodes(graph) {
        const result = [graph];
        if ("children" in graph)
            for (const i of graph.children)
                result.push(...collectNodes(i));
        return result;
    }

    const graph = buildGraph(funcs, opts, allData);
    const elts = collectNodes(graph);

    useLayoutEffect(() => {
        for (let i of elts) {
            if (!i.node) continue;
            const label = labelRefs.current[i.id];
            i.labels = [{ width: label.offsetWidth, height: label.offsetHeight, text: "not empty", ...(i.labelOpts ?? {}) }];
            i.layoutOptions = { ...NODE_OPTS, ...i.layoutOptions };
            if (!i.children || i.children.length == 0)
                i.layoutOptions["nodeLabels.placement"] = "INSIDE H_CENTER V_CENTER";
        }
        graph.layoutOptions = { ...graph.layoutOptions, ...GLOBAL_OPTS };

        elk.layout(graph).then(() => {
            graph.absX = graph.absY = 0;
            const svg = svgRef.current;
            svg.replaceChildren();
            for (let node of elts) {
                if (node.node) {
                    const box = boxRefs.current[node.id];
                    const label = labelRefs.current[node.id];
                    box.style.setProperty("--x", node.x);
                    box.style.setProperty("--y", node.y);
                    box.style.setProperty("--w", node.width);
                    box.style.setProperty("--h", node.height);
                    label.style.setProperty("--x", node.labels[0].x - node.x);
                    label.style.setProperty("--y", node.labels[0].y - node.y);
                }
                for (let edge of node.edges ?? []) {
                    for (let sec of edge.sections) {
                        const path = document.createElementNS(svgNS, "path");
                        let def = `M ${sec.startPoint.x} ${sec.startPoint.y} `;
                        for (let bend of sec.bendPoints ?? [])
                            def += `L ${bend.x} ${bend.y} `;
                        def += `L ${sec.endPoint.x} ${sec.endPoint.y}`;
                        path.setAttribute("d", def);
                        path.classList.add("edge", edge.cls);
                        svg.appendChild(path);
                    }
                }
            }
            svg.setAttribute("width", graph.width)
            svg.setAttribute("height", graph.height)
        }).catch(console.error)
    }, [funcs, opts]);

    return html`
        <div class="graph">
            ${elts.map(i => i.node ? html`
                <div class=${`node ${i.cls ?? ""}`} ref=${dom => {boxRefs.current[i.id] = dom;}}>
                    <div class="label" ref=${dom => {labelRefs.current[i.id] = dom;}}>${i.node}</div>
                </div>
            ` : null)}
            <svg width=0 height=0>
                <defs>
                    <marker id="arrow" viewBox="0 0 10 10" refX="10" refY="5"
                        markerWidth="10" markerHeight="10" orient="auto-start-reverse"
                        markerUnits="userSpaceOnUse">
                        <path d="M 0 0 L 10 5 L 0 10 z" fill="context-stroke" />
                    </marker>
                </defs>
            </svg>
            <svg ref=${svgRef}></svg>
        </div>
    `;
}

/**
 * Area with support for mouse-based zoom/pan
 */
function PanZoom({ children }) {
    let container = useRef(null);
    let element = useRef(null);
    let state = useRef({ x: 0, y: 0, scale: 1, isDragging: false });

    const ZOOM_STEP = 1.2;

    function update() {
        const {x, y, scale} = state.current;
        element.current.style.transform = `translate(${x}px, ${y}px) scale(${scale})`;
        element.current.style.setProperty("--scale", scale);
        element.current.style.transformOrigin = "top left";
    }

    function wheel(evt) {
        const area = element.current.getBoundingClientRect();
        const x = evt.clientX - area.left, y = evt.clientY - area.top;
        const factor = evt.deltaY > 0 ? 1 / ZOOM_STEP : ZOOM_STEP;
        state.current.x -= x * (factor - 1);
        state.current.y -= y * (factor - 1);
        state.current.scale *= factor;
        update();
    }

    function mouseDown(evt) {
        if (evt.button != 0) return;
        state.current.isDragging = true;
    }

    function mouseMove(evt) {
        if (!state.current.isDragging) return;
        evt.preventDefault();
        state.current.x += evt.movementX;
        state.current.y += evt.movementY;
        update();
    }

    function mouseUp() {
        state.current.isDragging = false;
    }

    useEffect(() => {
        document.addEventListener("mousemove", mouseMove);
        document.addEventListener("mouseup", mouseUp);
        return () => {
            document.removeEventListener("mousemove", mouseMove);
            document.removeEventListener("mouseup", mouseUp);
        }
    }, [])

    return html`
    <div class="panzoom" ref=${container} onWheel=${wheel} onMouseDown=${mouseDown}>
        <div class="panzoom--element" ref=${element}>${children}</div>
    </div>
    `;
}

/**
 * The whole viewer UI
 */
function Viewer({ file, onClose }) {
    const all = new Set();
    for (const mod of file.modules)
        for (const func of mod.functions)
            if (func.implemented) 
                all.add(func);

    const [selected, setSelected] = useState(new Set());
    const [opts, setOpts] = useState({
        view: "none",
        showAlloca: false,
        interfunc: false,
        dedup: true
    });
    const [unimplVisible, setUnimplVisible] = useState(false);

    function maybeSelectAll() {
        if (selected.size != all.size)
            setSelected(all);
        else
            setSelected(new Set());
    }

    function toggle(func, on) {
        if (on) selected.add(func);
        else selected.delete(func);
        setSelected(new Set(selected));
    }

    function modeEvt(evt) {
        setOpts({ ...opts, view: evt.target.value });
    }

    return html`
        <button onClick=${onClose} class="another-file">← Select another file</button>
        <div class="area">
            ${selected.size == 0 ? html`
            <div class="message">
                <h1>No functions currently selected</h1>
                <p>Select them on the right</p>
            </div>
            ` : html`
                <${PanZoom}>
                    <${FuncView} funcs=${selected} opts=${opts} allData=${file}/>
                <//>
            `}
        </div>
        <div class="side">
            <h2>Functions</h2>
            <label for="show-unimpl">
                <input type="checkbox" id="show-unimpl"
                checked=${unimplVisible}
                onChange=${e => setUnimplVisible(e.target.checked)}/>
                Show unimplemented in the list
            </label>
            <label for="all-funcs">
                <input type="checkbox" 
                    id="all-funcs"
                    checked=${selected.size != 0}
                    indeterminate=${selected.size != all.size && selected.size}
                    onChange=${maybeSelectAll}/>
                Select all implemented
            </label>
            ${file.modules.map(mod => html`
                <details open><summary>${mod.name}</summary>
                    ${mod.functions.map(func => {
                        if (!unimplVisible && !func.implemented) return null;
                        return html`
                            <label for=${"func-" + func.name} class=${"funcname" + (func.implemented ? "" : " unimpl")}>
                                <input type="checkbox" 
                                    id=${"func-" + func.name} 
                                    onChange=${evt => toggle(func, evt.target.checked)}
                                    checked=${selected.has(func)}
                                    />
                                ${func.demangled}
                            </label>
                        `;
                    })}
                </details>
            `)}
            <h2>View options</h2>
            <h3>Recorded instruction values:</h3>
            <label for="vals-none">
                <input type="radio" name="vals" id="vals-none"
                    value="none" onClick=${modeEvt} /> Hide
            </label>
            <label for="vals-table">
                <input type="radio" name="vals" id="vals-table"
                    value="table" onClick=${modeEvt} /> Table
            </label>
            <label for="vals-all">
                <input type="radio" name="vals" id="vals-all"
                    value="list" onClick=${modeEvt} /> List of unique
            </label>
            <label for="alloca">
                <input type="checkbox" id="alloca" checked=${opts.showAlloca}
                    onClick=${(e) => setOpts({...opts, showAlloca: e.target.checked})} />
                Show <code>alloca</code> uses
            </label>
            <label for="showthis">
                <input type="checkbox" id="showthis" checked=${opts.showThis}
                    onClick=${(e) => setOpts({...opts, showThis: e.target.checked})} />
                Show <code>this</code>-related vreg uses
            </label>
            <label for="interfunc">
                <input type="checkbox" id="interfunc" checked=${opts.interfunc}
                    onClick=${(e) => setOpts({...opts, interfunc: e.target.checked})} />
                Show inter-function data flow & calls
            </label>
            <label for="dedup">
                <input type="checkbox" id="dedup" checked=${opts.dedup}
                    onClick=${(e) => setOpts({...opts, dedup: e.target.checked})} />
                Merge duplicate edges
            </label>
        </div>
    `;
}

function App() {
    const [file, setFile] = useState(null);
    const [error, setError] = useState(null);
    if (file === null) {
        let errMsg = null;
        if (error)
            errMsg = html`<p class="error">${error}</p>`;

        function fileChanged(evt) {
            const file = evt.target.files[0];
            if (!file)
                return setError("No file selected!");
            const reader = new FileReader();
            reader.onload = () => {
                let json = null;
                try {
                    json = JSON.parse(reader.result);
                } catch(e) {
                    if (e instanceof SyntaxError)
                        return setError("Syntax error: " + e.message);
                    return setError("Some unknown error: " + e.message);
                }
                setFile(json);
            }
            reader.onerror = (err) => {
                setError("Could not read the file: " + err);
            }
            reader.readAsText(file);
        }
        return html`
            <div class="message">
                <h1>Select collected data file</h1>
                <input type="file" onChange=${fileChanged} />
                ${errMsg}
            </div>
        `;
    } else {
        return html`<${Viewer} file=${file} onClose=${() => setFile(null)}/>`
    }
}

render(
    html`<${App}/>`,
    document.querySelector("#app")
);

