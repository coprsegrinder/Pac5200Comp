# Step 84 report: the unexplained test failure

- **Result:** not reproduced and not explained; K-011 stays open.
- **Approach:** read every way the program ends; repeat the failing call 10,000 times the way the test makes it; look in the Windows logs; make the test able to narrow a recurrence down.
- **Files affected:** `tests/app_settings_check.cmake`, `docs/{known-issues,findings-log,test-log,progress}.md`. The program and the release package are unchanged.
- **Verification:** T-523, T-524; F-523.
- **What a recurrence would show:** output through a file removes CMake's pipe, so if that was the cause it will not recur; if it does, the message says whether the program reached its end.
- **Your check:** none needed in play; approve or say what else to try.
- **Approved:** 2026-12-08.
