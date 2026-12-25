# SOUNDWAVE

Read `HANDOFF.md` before changing anything: it has the team's decisions, the code's rules and the traps already found.

- Build and test: `cd backend && cmake -S . -B build && cmake --build build -j2 && ./build/test_dsa && ./build/test_storage && ./build/test_nn && python3 tests/api_test.py build`
- All writes go through `queue->submit` with a `Txn`. Never lock the store inside `submit`.
- After code changes: `bash deployment/scripts/make_release.sh`. After route changes: `python3 tools/generate_api_docs.py`. After record changes: `python3 tools/generate_format_docs.py`.
- Never say something works, or quote a number, without running it.
