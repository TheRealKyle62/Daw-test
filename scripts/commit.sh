#!/bin/sh
# scripts/commit.sh "message" path [path...]   commits exactly these paths, one person at a time
m=$1; shift; [ $# -gt 0 ] || { echo "name the files to commit"; exit 1; }
cd "$(git rev-parse --show-toplevel)" && exec flock /tmp/daw-git.lock sh -c 'm=$1; shift; git add -- "$@" && git -c user.name=TheRealKyle62 -c user.email=TheRealKyle62@users.noreply.github.com commit -q -m "$m" -- "$@" && git log --oneline -1' _ "$m" "$@"
