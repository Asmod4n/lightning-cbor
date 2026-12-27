#!/bin/bash
# usage: GH_TOKEN=<token> .github/verify_the_actions.sh
# Proves for each action that a workflow uses that its commit is the release that the comment names, and fails where
# one proof is missing:
# - The workflow names the action by its whole commit and by the tag of the release.
# - The release is immutable, so nobody can move its tag, and GitHub signed an attestation of it.
# - The tag of the repository of the action stands at that commit, so the commit is not one of a fork.
# - The signature of the commit is valid.
# - The database of GitHub knows no vulnerability of that version.
# Then it names the newest release of the same major version that passes the same proofs and is old enough that others
# had the time to find a fault in it. It changes no file: a person reads the changes and writes the new line.
set -euo pipefail
least_age_in_days=14
cd "$(dirname "$0")/workflows"

fault_of() { # <repository> <tag> <commit>
	local release commit advisories
	release=$(gh api "repos/$1/releases/tags/$2" --jq .immutable) || { echo "the release cannot be read"; return; }
	[ "$release" = true ] || { echo "the release is not immutable"; return; }
	gh release verify "$2" --repo "$1" >&2 || { echo "the attestation of the release is not valid"; return; }
	commit=$(gh api "repos/$1/commits/$2" --jq '[.sha, .commit.verification.verified] | @tsv') ||
		{ echo "the commit cannot be read"; return; }
	[ "${commit%%$'\t'*}" = "$3" ] || { echo "the tag stands at another commit: ${commit%%$'\t'*}"; return; }
	[ "${commit##*$'\t'}" = true ] || { echo "the signature of the commit is not valid"; return; }
	advisories=$(gh api "advisories?ecosystem=actions&affects=$1@${2#v}" --jq 'map(.ghsa_id) | join(" ")') ||
		{ echo "the vulnerabilities cannot be read"; return; }
	[ -z "$advisories" ] || echo "a vulnerability is known: $advisories"
}

newest_release_that_is_old_enough() { # <repository> <major version>
	gh api "repos/$1/releases?per_page=100" --jq ".[] | select((.draft or .prerelease | not) and .immutable
		and (.tag_name | test(\"^$2\\\\.[0-9]+\\\\.[0-9]+\$\"))
		and (.published_at | fromdateiso8601) < now - $least_age_in_days * 86400) | .tag_name" | sort -V | tail -1
}

failed=0
uses=$(grep -hoE 'uses:.*' ./*.yml | sort -u)
seen=""
while read -r _ action hash tag; do
	name=${action%@*}
	repository=$(cut -d/ -f1,2 <<< "$name")
	commit=${action##*@}
	if ! [[ $commit =~ ^[0-9a-f]{40}$ && $hash == "#" && $tag =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
		echo "::error::$action: the workflow names no whole commit with the tag of its release"
		failed=1
		continue
	fi
	case " $seen " in *" $repository@$commit "*) continue ;; esac
	seen="$seen $repository@$commit"
	fault=$(fault_of "$repository" "$tag" "$commit")
	if [ -n "$fault" ]; then
		echo "::error::$repository $tag: $fault"
		failed=1
	else
		echo "$repository $tag: every proof holds"
	fi
	newest=$(newest_release_that_is_old_enough "$repository" "${tag%%.*}")
	if [ -n "$newest" ] && [ "$newest" != "$tag" ] && [ "$(printf '%s\n' "$tag" "$newest" | sort -V | tail -1)" = "$newest" ]; then
		new_commit=$(gh api "repos/$repository/commits/$newest" --jq .sha)
		fault=$(fault_of "$repository" "$newest" "$new_commit")
		if [ -z "$fault" ]; then
			echo "::notice::a newer release passes every proof: $repository@$new_commit # $newest. The changes: https://github.com/$repository/compare/$commit...$new_commit"
		else
			echo "::warning::$repository $newest is newer and is not taken: $fault"
		fi
	fi
done <<< "$uses"
exit $failed
