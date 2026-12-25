# Progress

Last updated 26 December 2026.

| Phase | State |
|---|---|
| 1. Foundation | Done and tested |
| 2. Core music app | Done and tested |
| 3. Intelligent discovery | Done and tested, including the KD-tree, ball tree and graph indexes |
| 4. Social | Done and tested |
| 5. The 15 data structures | Done and tested. Each powers a feature you can click |
| 6. Binary persistence | Done and tested, including Huffman |
| 7. Administration | Done and tested |
| 8. Deployment | One-command Azure script, rehearsed in full on one computer. **Not yet run on real VMs** |
| 9. Final checks | Done on one computer. Demo video, classmates' load test and viva practice remain |

## What was measured (one 2-core Linux machine)

| Check | Result |
|---|---|
| Data structure tests | 32,093 of 32,093 |
| Storage tests | 27 of 27 |
| Neural network and search tests | 19 of 19 |
| End-to-end API tests | 125 of 125, and again with memory checking on |
| Browser run at desktop and phone size | 24 of 24 |
| `kill -9` while 20 people write | 717 confirmed changes, 0 lost. Earlier runs the same |
| 40 users for 15 seconds | 11,723 requests, 0 errors, every record accounted for, before and after a restart |
| Typical response | 1 to 2 ms; 95% under 5 ms |
| 40 sign-ins at the same instant | about 5 s for the slowest, because password hashing is slow on purpose |
| Search over 20,000 vectors | graph index checks 719 and finds 99.1% of the right top ten |
| Bloom filter | 1.13% false positives, target 1% |
| Neural network | average error 0.018 on 2,863 held-out synthetic phrases; 16 of 20 hand-written queries fully correct (looked at once while improving the data, so slightly optimistic) |
| Deployment rehearsal | both machines set up, HTTPS, sign-in, music, second run keeps data |

What is left is listed in [HANDOFF.md](../HANDOFF.md).
