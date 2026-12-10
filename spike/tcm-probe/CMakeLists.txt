cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr HINTS $ENV{ZEPHYR_BASE})
project(tcm-probe)
target_sources(app PRIVATE src/main.c)
