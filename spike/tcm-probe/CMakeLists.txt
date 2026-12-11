cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr HINTS $ENV{ZEPHYR_BASE})
project(tcm-probe)
target_sources(app PRIVATE src/main.c)
# -DPROBE_J2=1: probe an external TCM on J2 (P0.06/P0.08) instead of the TCM 515
if(PROBE_J2)
  target_compile_definitions(app PRIVATE PROBE_J2)
endif()
