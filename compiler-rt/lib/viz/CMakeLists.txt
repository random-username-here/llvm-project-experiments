add_compiler_rt_component(viz)

include_directories(../../../llvm/include/)
add_compiler_rt_runtime(clang_rt.viz
  STATIC
  ARCHS ${COMPILER_RT_SUPPORTED_ARCH}
  #OBJECT_LIBS RTSanitizerCommon RTSanitizerCommonLibc
  CFLAGS -fno-exceptions -fno-rtti -O0
  SOURCES ./data_flow.cpp
  PARENT_TARGET viz
)
