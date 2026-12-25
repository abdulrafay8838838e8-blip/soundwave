# Progress

Last updated 26 December 2026.

| Phase | State |
|---|---|
| 1. Foundation | Done and tested |
| 2. Core music app | Done and tested |
| 3. Intelligent discovery | Done and tested, except the KD-tree, ball tree and graph indexes (yours; search falls back to exact) |
| 4. Social | Done and tested |
| 5. The 15 data structures | **0 of 15 written.** Interfaces, features and tests are waiting |
| 6. Binary persistence | Done and tested, except real Huffman compression (yours) |
| 7. Administration | Done and tested |
| 8. Deployment | Scripts written, web server settings checked. **Never run on a real VM** |
| 9. Final checks | Tests, load test and browser checks done on one computer. Demo video, classmates' load test and viva practice remain |

## What was measured (one 2-core Linux machine, normal build with stand-ins)

| Check | Result |
|---|---|
| Storage tests | 27 of 27 |
| Neural network and search tests | 18 of 18 |
| End-to-end API tests | 119 of 119 |
| Same, with test doubles in place of your structures | 121 of 121, so the locked features work once something fills the interface |
| `kill -9` while 20 people write | 0 of about 750 confirmed changes lost, in every run |
| 40 users for 15 seconds | 11,746 requests, 0 errors, every record accounted for, before and after a restart |
| Typical response | 1 to 2 ms; 95% under 5 ms |
| 40 sign-ins at the same instant | about 4.5 s for the slowest. Password hashing is slow on purpose; expect longer on a 1-core VM |
| Address and undefined-behaviour sanitizers | clean |
| Thread sanitizer | one report, a known false alarm: the reference count of a shared exception is inside the system C++ library, which the tool can't see |
| Browser run at desktop and phone size | 17 of 17, with test doubles |
| Neural network | average error 0.018 on 2,863 held-out synthetic phrases; 16 of 20 hand-written queries fully correct |

The 20 hand-written queries were looked at while improving the training data once, so treat 16 of 20 as slightly optimistic.

## What is left, in order

1. Ask the TA about the change of application and about AI use (`PROPOSAL.md`).
2. Write the 15 structures (`dsa/TASKS.md`), committing one at a time.
3. Rebuild with `-DSW_STRICT=ON`, run every test, and rerun the load test. Update the numbers here and the table in the README.
4. Deploy to two VMs (`deployment/DEPLOY.md`) and check from ITU Wi-Fi and mobile data.
5. Load test with classmates.
6. Record the 3 to 5 minute video. Practise the viva with `viva/VIVA.md`.
