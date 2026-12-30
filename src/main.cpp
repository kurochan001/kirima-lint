// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
#include "lint.h"
#include <iostream>

int main(int argc, char **argv) {
    kl::Options options;
    kl::Report report(options);
    try {
        kl::parse(options, kl::Strings(argv + 1, argv + argc));
        if (options.help) {
            kl::usage();
            return 0;
        }
        if (options.version) {
            std::cout << "kirima-lint " KL_VERSION " (slang " KL_SLANG_REVISION ")\n";
            return 0;
        }
        kl::analyze(report);
    } catch (const std::invalid_argument &e) {
        report.fail(2, "KL-INPUT", report.local("Invalid input: ", "入力エラー: ") + e.what());
    } catch (const std::exception &e) {
        report.fail(3, "KL-INTERNAL", report.local("Internal error: ", "内部エラー: ") + e.what());
    }
    return report.output();
}
