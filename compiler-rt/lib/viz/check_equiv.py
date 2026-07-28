"""
    Check equivalence of rtdata header files.
    This tool strips out lines marked like this:

        // specific:begin
        ...
        // specific:end

    or like this:

        ... // specific:line
    
    This is not the most fancy tool, but it gets the job done.

"""
import sys
import difflib

def filter_specific(source, filename):
    res = ''
    specific = False
    for line in source.splitlines():
        line = line.strip()
        if line.endswith('specific:begin'):
            specific = True
        elif line.endswith('specific:end'):
            specific = False
        elif line.endswith('specific:line'):
            continue
        elif line and not specific:
            res += line + '\n'
    if specific:
        print('`specific:end` tag missing in ' + filename + '!')
        exit(1)
    return res

assert(len(sys.argv) == 3)
aname, bname = sys.argv[1], sys.argv[2]

print('Checking if ' + aname + ' and ' + bname + ' are equivalent')
a = filter_specific(open(aname, 'r').read(), aname)
b = filter_specific(open(bname, 'r').read(), bname)
if a != b:
    print('... not equivalent!')
    sys.stdout.writelines(difflib.context_diff(
        a.splitlines(keepends=True), 
        b.splitlines(keepends=True),
        fromfile=aname, tofile=bname
    ))
    exit(1)
else:
    print('... indeed, they are equivalent')
