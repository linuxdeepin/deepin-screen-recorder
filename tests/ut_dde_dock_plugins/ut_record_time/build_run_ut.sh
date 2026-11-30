#!/bin/bash

# SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
#
# SPDX-License-Identifier: GPL-3.0-or-later

HERE=$(cd "$(dirname "$0")" && pwd) || exit 1
source "$HERE/../../build-unit-test.sh"
cd "$HERE/../.." || exit 1
export DISPLAY="${DISPLAY:-:0}"
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}"

rm -rf ./ut_dde_dock_plugins/ut_record_time/build-ut
mkdir ./ut_dde_dock_plugins/ut_record_time/build-ut

cd ./ut_dde_dock_plugins/ut_record_time/build-ut
pwd
dsr_build_unit_test "$PWD" ut_record_time || exit 1

workdir=$(pwd)
executable=ut_record_time #可执行程序的文件名

#下面是覆盖率目录操作，一种正向操作，一种逆向操作
extract_info="*/dde-dock-plugins/*" #针对当前目录进行覆盖率操作
remove_info="*/ut_record_time/* *build-ut*"  # 精确匹配测试目录，避免误删路径含 tests 的源码

build_dir=$workdir
result_coverage_dir=$build_dir/html
result_report_dir=$build_dir/report/report_ut_record_time.xml
mkdir -p "$build_dir/report" || exit 1
test_status=0
ASAN_OPTIONS="fast_unwind_on_malloc=1" "$build_dir/$executable" \
    --gtest_output="xml:$result_report_dir" || test_status=$?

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
lcov $LCOV_IGN -d $build_dir -c -o $build_dir/coverage.info

lcov $LCOV_IGN --extract $build_dir/coverage.info $extract_info --output-file  $build_dir/coverage.info
lcov $LCOV_IGN --remove $build_dir/coverage.info $remove_info --output-file $build_dir/coverage.info

# genhtml 和 cp 由主脚本 test-prj-running.sh 统一处理（合并所有模块 .info 后生成一份整体 HTML 报告），
# 此处仅复制 JUnit XML 报告供 CI 统计用例数。
cp $build_dir/report/report_ut_record_time.xml ../../../../build-ut/report/report_ut_record_time.xml 2>/dev/null || true
# 收集 ASAN 日志（若存在）
cp $build_dir/asan_ut_record_time.log.* ../../../../build-ut/asan_ut_record_time.log 2>/dev/null || true  
exit "$test_status"
