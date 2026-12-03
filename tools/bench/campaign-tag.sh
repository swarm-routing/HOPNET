#!/usr/bin/env bash
# Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
# SPDX-License-Identifier: GPL-2.0-only
#
# Tags the commit a campaign plan's `ref` names as campaign/<generation> (#288),
# for .github/workflows/campaign-tag.yml: a plan with `freeze: true` runs every
# cell at that tag, and an agent session cannot create tags.
#
#   campaign-tag.sh <owner/repo> <generation> <ref>   needs gh and GH_TOKEN
#   campaign-tag.sh --self-test                       no network: a fake gh
#
# It tags only a commit on main, writes only refs/tags/campaign/*, and never
# moves a tag: one at another commit is refused (a moved ref means a new
# generation); at the same commit it is left as it is, also when a concurrent
# dispatch created it between the check and the create.
set -euo pipefail

# campaign_tag <repo> <generation> <ref>: 0 when campaign/<generation> names
# the ref's commit (created or already there), 1 otherwise. Calls `gh`, which
# the self-test replaces with a function.
campaign_tag() {
  local repo=$1 generation=$2 ref=$3 sha status tag have
  local summary=${GITHUB_STEP_SUMMARY:-/dev/null}
  if [[ ! "$generation" =~ ^[A-Za-z0-9][A-Za-z0-9._-]*$ ]]; then
    echo "::error::generation '$generation' cannot name a tag"
    return 1
  fi
  sha=$(gh api "repos/$repo/commits/$ref" --jq .sha) || {
    echo "::error::$ref names no commit"
    return 1
  }
  # On main: main is the commit itself or ahead of it.
  status=$(gh api "repos/$repo/compare/$sha...main" --jq .status)
  if [[ "$status" != identical && "$status" != ahead ]]; then
    echo "::error::$ref ($sha) is not a commit on main (compare: $status)"
    return 1
  fi
  tag="campaign/$generation"
  # commits/<ref> dereferences an annotated tag to its commit; a lightweight
  # tag already names one.
  if gh api "repos/$repo/git/ref/tags/$tag" --silent 2>/dev/null; then
    have=$(gh api "repos/$repo/commits/refs/tags/$tag" --jq .sha)
    if [[ "$have" != "$sha" ]]; then
      echo "::error::$tag already exists at $have, not at $sha: pre-register a new generation"
      return 1
    fi
    echo "$tag = $sha ($ref), already there" >>"$summary"
    return 0
  fi
  if ! gh api -X POST "repos/$repo/git/refs" -f ref="refs/tags/$tag" -f sha="$sha" --jq .ref; then
    # Another dispatch may have created it meanwhile: the same commit is
    # success, any other (or no tag at all) a failure.
    have=$(gh api "repos/$repo/commits/refs/tags/$tag" --jq .sha 2>/dev/null || true)
    if [[ "$have" != "$sha" ]]; then
      echo "::error::could not create $tag at $sha (now: ${have:-absent})"
      return 1
    fi
  fi
  echo "$tag = $sha ($ref)" >>"$summary"
}

# --- self-test: a fake gh over in-memory refs ---------------------------------
declare -A FAKE_COMMITS=() FAKE_TAGS=()
FAKE_ON_MAIN=""   # space-separated commit SHAs main contains
FAKE_RACE=""      # on POST: "" creates; "same" / "other" fails, a racer having tagged that commit
FAKE_POSTS=0

fake_gh() {
  local path="" method=GET arg
  local -a fields=()
  shift # "api"
  while (($#)); do
    case $1 in
    -X) method=$2; shift 2 ;;
    -f) fields+=("$2"); shift 2 ;;
    --jq) shift 2 ;;
    -*) shift ;;
    *) path=$1; shift ;;
    esac
  done
  case $method:$path in
  POST:*/git/refs)
    FAKE_POSTS=$((FAKE_POSTS + 1))
    local name="" sha=""
    for arg in "${fields[@]}"; do
      case $arg in ref=refs/tags/*) name=${arg#ref=refs/tags/} ;; sha=*) sha=${arg#sha=} ;; esac
    done
    case $FAKE_RACE in
    "") FAKE_TAGS[$name]=$sha; echo "refs/tags/$name" ;;
    same) FAKE_TAGS[$name]=$sha; return 1 ;;
    other) FAKE_TAGS[$name]=c0ffee; return 1 ;;
    esac ;;
  GET:*/commits/refs/tags/*)
    local name=${path#*/commits/refs/tags/}
    [[ -n "${FAKE_TAGS[$name]:-}" ]] || return 1
    echo "${FAKE_TAGS[$name]}" ;;
  GET:*/git/ref/tags/*)
    [[ -n "${FAKE_TAGS[${path#*/git/ref/tags/}]:-}" ]] ;;
  GET:*/compare/*...main)
    local sha=${path#*/compare/}
    sha=${sha%...main}
    if [[ " $FAKE_ON_MAIN " == *" $sha "* ]]; then echo ahead; else echo diverged; fi ;;
  GET:*/commits/*)
    local ref=${path#*/commits/}
    [[ -n "${FAKE_COMMITS[$ref]:-}" ]] || return 1
    echo "${FAKE_COMMITS[$ref]}" ;;
  *) echo "fake gh: unexpected $method $path" >&2; return 2 ;;
  esac
}

self_test() {
  gh() { fake_gh "$@"; }
  local fails=0
  check() { # check <description> <expected status> <args...>
    local what=$1 want=$2 got=0
    shift 2
    campaign_tag "$@" >/dev/null 2>&1 || got=$?
    if [[ $got != "$want" ]]; then
      echo "FAIL  $what (status $got, want $want)"
      fails=$((fails + 1))
    fi
  }
  reset() {
    FAKE_COMMITS=([main]=aaa111 [old]=bbb222 [side]=ccc333)
    FAKE_ON_MAIN="aaa111 bbb222"
    FAKE_TAGS=()
    FAKE_RACE=""
    FAKE_POSTS=0
  }
  local r=o/r

  reset; check "a generation that cannot name a tag is refused" 1 $r "-bad" main
  reset; check "a ref that names no commit is refused" 1 $r g1 nowhere
  reset; check "a commit off main is refused" 1 $r g1 side
  [[ -z "${FAKE_TAGS[campaign/g1]:-}" ]] || { echo "FAIL  a refused ref left a tag"; fails=$((fails + 1)); }

  reset; check "a new tag is created" 0 $r g1 main
  [[ "${FAKE_TAGS[campaign/g1]:-}" == aaa111 ]] || { echo "FAIL  the new tag names the ref's commit"; fails=$((fails + 1)); }
  check "the same tag at the same commit is left as it is" 0 $r g1 main
  ((FAKE_POSTS == 1)) || { echo "FAIL  a tag already there is not created again"; fails=$((fails + 1)); }
  check "the same tag at another commit is refused" 1 $r g1 old
  [[ "${FAKE_TAGS[campaign/g1]}" == aaa111 ]] || { echo "FAIL  a refused tag was moved"; fails=$((fails + 1)); }

  reset; FAKE_RACE=same; check "a concurrent create at the same commit is success" 0 $r g2 main
  reset; FAKE_RACE=other; check "a concurrent create at another commit is refused" 1 $r g2 main

  if ((fails)); then
    echo "campaign-tag self-test: $fails failure(s)"
    return 1
  fi
  echo "campaign-tag self-test: ok"
}

if [[ ${1:-} == --self-test ]]; then
  self_test
elif (($# == 3)); then
  campaign_tag "$@"
else
  echo "usage: $0 <owner/repo> <generation> <ref> | --self-test" >&2
  exit 2
fi
