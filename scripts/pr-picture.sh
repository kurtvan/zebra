#!/bin/bash
# Uploads a screenshot for a pull request and prints the Markdown to paste into its description.
# Pictures go on their own branch (pr-pictures), so they never join the app's history.
# The repository is PUBLIC, and a deleted picture stays in its history: look at the picture first.
# What must never be in one: docs/issues/AGENTS.md, section 6.
#
# usage: scripts/pr-picture.sh PR_NUMBER PICTURE "what it shows"

set -eu

repo="kurtvan/zebra"
branch="pr-pictures"
widest=1600 # pixels: small enough to load fast, large enough to read the editor's text

if [ $# -ne 3 ] || [ ! -f "$2" ]; then
    echo 'usage: scripts/pr-picture.sh PR_NUMBER PICTURE "what it shows"' >&2
    exit 1
fi

number="$1"
picture="$2"
caption="$(printf '%s' "$3" | tr '\n[]' ' ()')" # a new line or square bracket would break the Markdown
case "$number" in
    ''|*[!0-9]*) echo "pr-picture.sh: the pull request number comes first, e.g. 584" >&2; exit 1 ;;
esac

scratch="$(mktemp -d)"
trap 'rm -rf "$scratch"' EXIT

# Shrinks a picture wider than the limit; a smaller one keeps its size.
width="$(sips -g pixelWidth "$picture" 2>/dev/null | awk '/pixelWidth/ {print $2}')"
case "$width" in
    ''|*[!0-9]*) echo "pr-picture.sh: $picture isn't a picture" >&2; exit 1 ;;
esac
if [ "$width" -gt "$widest" ]; then
    sips -s format jpeg -s formatOptions 85 --resampleWidth "$widest" "$picture" --out "$scratch/small.jpg" >/dev/null
else
    sips -s format jpeg -s formatOptions 85 "$picture" --out "$scratch/small.jpg" >/dev/null
fi
if [ ! -s "$scratch/small.jpg" ]; then # sips can fail without saying so
    echo "pr-picture.sh: couldn't convert $picture" >&2
    exit 1
fi
base64 -i "$scratch/small.jpg" -o "$scratch/lines"
tr -d '\n' < "$scratch/lines" > "$scratch/content"

name="$(basename "${picture%.*}" | tr -c 'A-Za-z0-9\n' '-')"
path="pr-$number/$name-$(date +%Y%m%d-%H%M%S).jpg"

# Another agent uploading at the same moment makes GitHub refuse one of the two: try again.
for attempt in 1 2 3; do
    if gh api -X PUT "repos/$repo/contents/$path" -f branch="$branch" \
        -f message="Picture for #$number" -F content=@"$scratch/content" >/dev/null 2>"$scratch/error"; then
        echo "![$caption](https://raw.githubusercontent.com/$repo/$branch/$path)"
        exit 0
    fi
    sleep "$attempt"
done
cat "$scratch/error" >&2
exit 1
