#!/usr/bin/env bash
# Demo 6: the comparison table, generated from results/*.json by tools/compare.py.
source "$(dirname "$0")/demo_common.sh"
record demo_6_table
say "Every number comes from results/*.json; the table is generated, not typed"
host 'python3 tools/compare.py $(ls results/*-dev-seed42.json) | cut -c1-400'
