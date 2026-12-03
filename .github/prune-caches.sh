#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
#
# Keeps only the newest cache of a kind on this branch. The workflows save
# their ccache (and X11's vcpkg archives) under a key of the run's id, and
# the next run restores the newest by its prefix; nothing removed the old
# ones, which piled up past GitHub's 10 GB per repository, and GitHub then
# evicted what the builds needed: the Qt of one runner flavor, downloaded
# again for 8 minutes (2026-11-18). Called right after a save.
#
#   .github/prune-caches.sh <key prefix> <key just saved>
#
# Needs GH_TOKEN with actions: write; GITHUB_REPOSITORY and GITHUB_REF come
# from the run. A delete that fails (a race with another run) is skipped.
set -euo pipefail

prefix=$1
keep=$2
gh cache list -R "$GITHUB_REPOSITORY" --ref "$GITHUB_REF" --key "$prefix" \
  --limit 100 --json id,key --jq ".[] | select(.key != \"$keep\") | .id" |
  while read -r id; do
    gh cache delete "$id" -R "$GITHUB_REPOSITORY" >/dev/null 2>&1 &&
      echo "deleted cache $id" || echo "cache $id: not deleted"
  done
