#!/bin/bash
# Run agy on the #868 Perl->Python jobs, in order, until Gemini weekly quota left <= 5 %.
# One worktree and branch per job; each round is a fresh agy session that resumes from
# the branch and PROGRESS-868.md. A watcher stops a round when the quota crosses 5 %.
set -u
A=~/agy; L=$A/log-868.txt; AGY=~/.local/bin/agy; STOP=5
left() { $AGY usage 2>/dev/null | awk -F'\t' -v w="$1" '$1=="Gemini Models" && $2==w {gsub("%","",$3); print int($3)}'; }
log() { echo "$(date '+%F %H:%M') $*" >> $L; }
git -C ~/ecce-dev fetch -q origin
for job in jobmonitor helpers retired; do
  wt=$A/wt-868-$job; br=wip/agy-868-$job
  [ -d $wt ] || git -C ~/ecce-dev worktree add -q $wt -b $br origin/main
  for round in 1 2 3 4 5 6; do
    [ -f $wt/.agy-done ] && break
    w=$(left "Weekly Limit Remaining"); h=$(left "Five Hour Limit Remaining")
    log "$job round $round: gemini weekly left ${w}% 5h left ${h}%"
    [ -n "$w" ] && [ "$w" -le $STOP ] && { log "STOP: weekly quota at ${w}%"; exit 0; }
    while [ -n "$h" ] && [ "$h" -le 3 ]; do log "5h window empty, waiting"; sleep 1800; h=$(left "Five Hour Limit Remaining"); done
    cat $A/perl-header.txt $A/task-$job.txt > $A/prompt-$job.txt
    cd $wt
    # setsid makes agy lead its own session, so the watcher can stop it and its children by session id.
    setsid $AGY --sandbox --mode accept-edits --settings '{"toolPermission":"always-proceed"}' \
        --add-dir $wt --model gemini-4-neon-high --output-format json --print-timeout 2h \
        -p="$(cat $A/prompt-$job.txt)" > $A/out-$job-$round.json 2> $A/err-$job-$round.txt < /dev/null &
    pid=$!; cd $A
    while kill -0 $pid 2>/dev/null; do
      sleep 300; w=$(left "Weekly Limit Remaining")
      if [ -n "$w" ] && [ "$w" -le $STOP ]; then log "quota ${w}% mid-round: stopping $job"; pkill -TERM -s $pid 2>/dev/null; fi
    done
    wait $pid; log "$job round $round ended rc=$? head $(git -C $wt rev-parse --short HEAD) commits $(git -C $wt rev-list --count origin/main..HEAD)"
  done
  [ -f $wt/.agy-done ] && log "$job DONE" || { log "$job not done after 6 rounds; stopping"; exit 0; }
done
log "ALL JOBS DONE"
