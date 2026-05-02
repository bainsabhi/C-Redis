#!/usr/bin/env bash
# Build the server. Produces ./redis in the repo root.
set -e
clang -std=c2x -Wall -Wno-unused-variable -lpthread -o redis src/main.c
echo "Built ./redis"
