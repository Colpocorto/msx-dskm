#!/bin/sh

gcc -std=c89 -pedantic-errors -Wall -Wextra \
    -Wmissing-prototypes -Wstrict-prototypes \
    -Wold-style-definition -g -O2 -o dskm dskm.c
