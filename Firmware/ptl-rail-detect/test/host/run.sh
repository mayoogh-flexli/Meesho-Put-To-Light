#!/bin/sh
# Host test of the detection engine (needs g++). Usage: ./test/host/run.sh [-DS_INTERLEAVED=1 ...]
set -e
cd "$(dirname "$0")"
g++ -std=c++17 -O2 -Wall -Wextra "$@" -o /tmp/ptl_test_detect test_detect.cpp
/tmp/ptl_test_detect
