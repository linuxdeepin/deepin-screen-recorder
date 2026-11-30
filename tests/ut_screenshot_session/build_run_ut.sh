#!/bin/bash

# SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: GPL-3.0-or-later

set -e

HERE=$(cd "$(dirname "$0")" && pwd)
source "$HERE/../build-unit-test.sh"
BUILD="$HERE/build-ut"

rm -rf "$BUILD"
mkdir -p "$BUILD/report" "$BUILD/html"

cd "$BUILD"
export QT_QPA_PLATFORM=offscreen
dsr_build_unit_test "$BUILD" ut_screenshot_session

test_status=0
./ut_screenshot_session -o report/report_ut_screenshot_session.xml,junitxml || test_status=$?

# lcov 2.x 在 capture/extract/remove/merge 阶段会对 gcov 计数器行号与源码
# 不一致(inconsistent/mismatch)直接报错退出，导致覆盖率静默丢失(错误被
# 2>/dev/null 吞掉时尤甚)；lcov 1.x 不支持 --ignore-errors 选项。
# 因此仅 lcov >= 2 时追加忽略参数，lcov 1.x 保持原有行为不变。
# lcov --version 输出形如 "lcov: LCOV version 2.2"（无 "lcov-2.x" 连字符
# 格式，不能按包名格式匹配），提取首个版本号取主版本判断。
LCOV_MAJOR=$(lcov --version 2>/dev/null | grep -oE '[0-9]+(\.[0-9]+)+' | head -1 | cut -d. -f1)
LCOV_IGN=""
if [ "${LCOV_MAJOR:-0}" -ge 2 ]; then
    LCOV_IGN="--ignore-errors inconsistent,mismatch"
fi
lcov $LCOV_IGN -d . -c -o ut_screenshot_session_coverage.info 2>/dev/null || true
lcov $LCOV_IGN --extract ./ut_screenshot_session_coverage.info \
    '*/src/screenshot/*' \
    '*/src/ext-image-capture/framepumpworker.cpp' \
    --output-file ut_screenshot_session_coverage.info 2>/dev/null || true

cp report/report_ut_screenshot_session.xml ../../../build-ut/report/ 2>/dev/null || true
exit "$test_status"
