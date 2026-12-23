#!/bin/bash
# Survey of drawing tricks over one scripted segment. usage: survey.sh NAME SCRIPT|- SAVE|- FROM TO   (result: captures/NAME/gstat.txt)
export BUILD=${BUILD:-build-pgo}; cd "$(dirname "$0")/.."; [ "$3" != - ] && export SAVE=$3; export PR2_GSTAT=1 PR2_NORASTER=1 PR2_NAV_UNTIL=$4 FULL=1; T=${T:-58} bash tools/seg.sh $1 $2 $4 $5 100000 2 2 | head -1
