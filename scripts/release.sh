#!/bin/sh
# Builds a release of QuranPoint into dist/release: the firmware, the release
# key's signature on it, the licenses and the checksums. With -publish, makes
# the release on GitHub, where the X3 looks for updates. The version is
# platformio.ini's, its notes in CHANGELOG.md. The key stays in the Keychain
# (quranpoint-release), which asks before it's read: allow it once, never
# always.
set -eu
cd "$(dirname "$0")/.."

fail() {
	echo "release: $*" >&2
	exit 1
}
publish=
if [ "${1:-}" = -publish ]; then
	publish=1
	shift
fi
version=${1:?usage: scripts/release.sh [-publish] X.Y.Z}
version=${version#v}
repo=TowardsIkhlaas/quranpoint
asset=quranpoint-$version-x3.bin

configured=$(sed -n 's/^version = //p' platformio.ini | head -n1)
[ "$configured" = "$version" ] || fail "platformio.ini says $configured"
notes=$(awk -v v="## $version" '$0 == v { on = 1; next } /^## / { on = 0 } on' CHANGELOG.md)
[ -n "$notes" ] || fail "no notes for $version in CHANGELOG.md"
clean=
[ -z "$(git status --porcelain)" ] && clean=1
head=$(git rev-parse HEAD)
if [ -n "$publish" ]; then
	[ -n "$clean" ] || fail "commit first: a release is built from a commit"
	GH_TOKEN=$(gh auth token --user ahmd-sh)
	export GH_TOKEN
	git fetch -q origin
	[ -n "$(git branch -r --contains "$head" --list 'origin/*')" ] || fail "push first: the release is tagged on GitHub"
	! gh release view "v$version" --repo "$repo" >/dev/null 2>&1 || fail "v$version is out already"
fi

out=dist/release
rm -rf "$out"
mkdir -p "$out"
[ ! -f .venv/bin/activate ] || . .venv/bin/activate
env -u GH_TOKEN -u GITHUB_TOKEN pio run -e gh_release
cp .pio/build/gh_release/firmware.bin "$out/$asset"
python3 scripts/build_release_license.py --env gh_release --repository "$repo" --output "$out/LICENSE"
[ "$(git rev-parse HEAD)" = "$head" ] || fail "HEAD moved while it built"

(cd "$out" && shasum -a 256 "$asset" >checksums.txt)
if [ -n "$clean" ]; then
	echo "signing $asset: the Keychain asks to give the release key to security; Allow, not Always Allow"
	/usr/bin/security find-generic-password -s quranpoint-release -w | base64 -d |
		openssl dgst -sha256 -keyform DER -sign /dev/stdin -out "$out/$asset.sig" "$out/checksums.txt"
	key=$(mktemp)
	trap 'rm -f "$key"' EXIT
	{
		printf '3059301306072a8648ce3d020106082a8648ce3d030107034200'
		sed -n '/{$/,/}/p' src/network/UpdateKey.h | grep -o '0x[0-9a-f][0-9a-f]' | sed 's/0x//' | tr -d '\n'
	} | xxd -r -p >"$key"
	openssl dgst -sha256 -keyform DER -verify "$key" -signature "$out/$asset.sig" "$out/checksums.txt" ||
		fail "the key in the Keychain isn't the one in the firmware"
else
	echo "not signed: the key goes only to a release built from a commit"
fi
ls -l "$out"

if [ -n "$publish" ]; then
	printf '%s\n' "$notes" | gh release create "v$version" --repo "$repo" --target "$head" --title "$version" --notes-file - --draft "$out"/*
	gh release edit "v$version" --repo "$repo" --draft=false >/dev/null
fi
