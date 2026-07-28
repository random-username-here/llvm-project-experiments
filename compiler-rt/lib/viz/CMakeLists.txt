include_directories(..)

function(check_equiv DEP_NAME A B)
    add_custom_target(
        ${DEP_NAME}
        ALL
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_equiv.py ${A} ${B}
        COMMENT "Assert what ${A} and ${B} are equivalent headers"
    )
endfunction()

check_equiv(viz_rtdata_base_same ${CMAKE_CURRENT_SOURCE_DIR}/RtData.h ${LLVM_MAIN_SRC_DIR}/include/llvm/RtData/RtData.h)
check_equiv(viz_rtdata_data_same ${CMAKE_CURRENT_SOURCE_DIR}/DataFlowViz.h ${LLVM_MAIN_SRC_DIR}/include/llvm/RtData/DataFlowViz.h)

add_compiler_rt_component(viz)

add_compiler_rt_runtime(clang_rt.viz
  STATIC
  ARCHS ${COMPILER_RT_SUPPORTED_ARCH}
  CFLAGS -fno-exceptions -fno-rtti -ffreestanding
  SOURCES DataFlowViz.cpp
  DEPS viz_rtdata_base_same viz_rtdata_data_same
  OBJECT_LIBS RTSanitizerCommon RTSanitizerCommonLibc RTSanitizerCommonSymbolizer
  PARENT_TARGET viz
)
