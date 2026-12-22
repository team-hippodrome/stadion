#!/usr/bin/env bash
# Opens (or updates) the pull request that moves Stadion's libultraship pin to the fork's latest main.
# Run by .github/workflows/update-libultraship.yml; needs git, gh (GH_TOKEN) and GITHUB_REPOSITORY.
# DRY_RUN=1: prints what it would do, and pushes and opens nothing.
#
# Does nothing when the pin is current, when an open pull request already has the latest version, or when an update to
# exactly that version was closed without merging. An open update pull request gets a new commit on its branch, so work
# pushed there (new shader warm-up lists, say) is kept.
set -euo pipefail

LUS=team-hippodrome/libultraship
BRANCH=libultraship-update
TITLE="Update libultraship to the latest main"
OWNER=${GITHUB_REPOSITORY%%/*}
REPO=repos/$GITHUB_REPOSITORY

pin() { git ls-tree "$1" libultraship | awk '{print $3}'; }
output() { if [ -n "${GITHUB_OUTPUT:-}" ]; then echo "$1" >> "$GITHUB_OUTPUT"; fi; }

git fetch -q origin main
new=$(gh api "repos/$LUS/commits/main" --jq .sha)
cur=$(pin origin/main)
if [ "$new" = "$cur" ]; then
    echo "libultraship is current ($cur)"
    exit 0
fi

for head in $(gh api "$REPO/pulls?state=open&per_page=100" \
        --jq '.[] | select(.head.repo.full_name == .base.repo.full_name) | .head.ref'); do
    git fetch -q origin "$head"
    if [ "$(pin FETCH_HEAD)" = "$new" ]; then
        echo "the open pull request from $head already has $new"
        exit 0
    fi
done

marker="<!-- libultraship $new -->"
closed=$(gh api "$REPO/pulls?state=closed&head=$OWNER:$BRANCH&per_page=100" \
    --jq ".[] | select(.merged_at == null and ((.body // \"\") | contains(\"$marker\"))) | .number")
if [ -n "$closed" ]; then
    echo "an update to $new was closed without merging (#${closed//$'\n'/, #})"
    exit 0
fi

number=$(gh api "$REPO/pulls?state=open&head=$OWNER:$BRANCH" --jq '.[0].number // empty')
force=()
if [ -n "$number" ]; then
    git fetch -q origin "$BRANCH"
    base=$(git rev-parse FETCH_HEAD)
else
    base=$(git rev-parse origin/main) # a branch left over from a merged or closed update starts again from main
    force=(--force)
fi

body=$(mktemp)
{
    echo "$marker"
    echo "Moves the libultraship pin from \`${cur:0:8}\` to \`${new:0:8}\`, the latest \`main\`"
    echo "([all changes](https://github.com/$LUS/compare/$cur...$new)). Opened automatically by"
    echo "\`.github/workflows/update-libultraship.yml\`."
    echo
    echo "**Merged into libultraship since then**"
    echo
    gh api "repos/$LUS/compare/$cur...$new" --jq '
        [.commits[] | select((.parents | length) > 1) | .commit.message | split("\n")
         | {n: (.[0] | capture("^Merge pull request #(?<n>[0-9]+)").n), t: (.[2] // .[0])}] | reverse
        | if length == 0 then "- (no merged pull requests, see all changes)"
          else .[] | "- [\(.t | gsub("[\\[\\]<>@`]"; ""))](https://github.com/'"$LUS"'/pull/\(.n))" end'
    echo
    echo "**Before merging**"
    echo
    echo "- The Build run on this branch passes. It only compiles: nothing here has run the game."
    echo "- Compare the replays with \`main\` (\`tools/run_replays.py\`)."
    echo "- If the renderer's shader options changed, record the shader warm-up lists again (docs/BUILDING.md,"
    echo "  \"Shader coverage\"), or shaders are built in the middle of a battle."
} > "$body"

if [ -n "${DRY_RUN:-}" ]; then
    echo "would move $cur -> $new on $BRANCH ($([ -n "$number" ] && echo "updating #$number" || echo "new pull request"))"
    cat "$body"
    exit 0
fi

git checkout -q --detach "$base"
git update-index --cacheinfo "160000,$new,libultraship"
git commit -q -m "Update libultraship to ${new:0:8}"
git push -q ${force[@]+"${force[@]}"} origin "HEAD:refs/heads/$BRANCH"
if [ -n "$number" ]; then
    gh api -X PATCH "$REPO/pulls/$number" -F "body=@$body" --jq .html_url
else
    gh api "$REPO/pulls" -f "title=$TITLE" -f "head=$BRANCH" -f base=main -F "body=@$body" --jq .html_url
fi
output "branch=$BRANCH"
