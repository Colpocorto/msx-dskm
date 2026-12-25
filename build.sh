#!/bin/sh

gcc -std=c89 -pedantic-errors -Wall -Wextra \
    -Wmissing-prototypes -Wstrict-prototypes \
    -Wold-style-definition -O2 -o dskm dskm.c
