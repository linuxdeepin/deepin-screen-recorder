#!/bin/bash

# SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: GPL-3.0-or-later

HERE=$(cd "$(dirname "$0")" && pwd) || exit 1
source "$HERE/../build-unit-test.sh"
cd "$HERE/.." || exit 1
export DISPLAY="${DISPLAY:-:0}"
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}"

rm -rf ./ut_pin_screenshots/build-ut
mkdir ./ut_pin_screenshots/build-ut

cd ./ut_pin_screenshots/build-ut
dsr_build_unit_test "$PWD" ut_pin_screenshots || exit 1

mkdir -p html report

executable=ut_pin_screenshots

extract_info="*/pin_screenshots/*"
remove_info="*tests* *build-ut*"

ASAN_OPTIONS="fast_unwind_on_malloc=1"
test_status=0
"./$executable" --gtest_output="xml:report/report_${executable}.xml" || test_status=$?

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
lcov $LCOV_IGN -d . -c -o ${executable}_coverage.info 2>/dev/null || true
lcov $LCOV_IGN --extract ./${executable}_coverage.info $extract_info --output-file ${executable}_coverage.info 2>/dev/null || true
lcov $LCOV_IGN --remove ./${executable}_coverage.info $remove_info --output-file ${executable}_coverage.info 2>/dev/null || true

# genhtml 和 cp 由主脚本 test-prj-running.sh 统一处理（合并所有模块 .info 后生成一份整体 HTML 报告），
# 此处仅复制 JUnit XML 报告供 CI 统计用例数。
cp ./report/report_${executable}.xml ../../../build-ut/report/ 2>/dev/null || true

exit "$test_status"
