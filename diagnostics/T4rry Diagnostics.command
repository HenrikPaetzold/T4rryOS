#!/bin/bash
# Double-click in Finder: opens Terminal and starts the console.
exec "$(dirname "$0")/t4rry-diag" "$@"
