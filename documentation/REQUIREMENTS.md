# Requirements check

Against `DSA_Final_Project_Requirements.pdf`. "Tested" means a test in this repo checks it.

| Requirement | State |
|---|---|
| 15 structures, own implementations, each powering a feature | **Not done.** Interfaces, features and tests are ready. The code is yours to write |
| All data in binary files, `fstream`, no database, JSON or CSV storage | Done, tested. CSV is only read by the importer and trainer |
| Everything survives a restart | Done, tested, including `kill -9` |
| Fixed-size records at header + n x size | Done, tested |
| Header with magic, version, count | Done, tested |
| Append-only log | Done, tested |
| Index file or offset table | Done, tested |
| Huffman-compressed data in a file | File and feature ready; waits for your Huffman.h |
| Rebuild structures at start-up | Done, tested |
| File formats in the README | Done, linked |
| A feature that uses stored history while running | Done: playlist history reads the log; snapshots and time machine wait for your code |
| Accounts, salted hashes, tokens | Done, tested |
| 30 users at once | Done, tested with 40 on one machine. Repeat it with classmates on the real VMs |
| One worker, circular queue | Worker done, tested; the queue itself is yours |
| Others see changes in a few seconds | Done by polling |
| X per Y limit on the server | Done, tested: uploads, messages, playlist changes, mood searches |
| 8+ live settings, `config.bin`, GET and PUT `/admin/config`, admin page, lock | Done, tested: 14 settings |
| Bonus: test mode | Done |
| Two VMs, HTTPS, CORS, ports | Scripts ready. **Not deployed** |
| One-line restart | Script ready |
| Accessibility list | Built for it; keyboard, names and phone layout checked in a browser. Have a person try it too |
| Git history from day one | This repo starts on 25 December 2026 |
| Demo video, live URLs | Not done |

## Conflicts and how they were settled

1. **"Build everything" against "AI must not generate your data structures".** The course rule wins. The structures, and the three vector indexes from your diagram, are left to you.
2. **The brief asks for a working app before the structures exist.** Six slow, labelled stand-ins let the server start; nine features stay locked. `SW_STRICT` proves none are left.
3. **"Built-in structures are allowed, 12 is enough"**, as noted earlier in the project. The written rules say 15, written by you, with only `std::string`, raw arrays and `std::vector` as a growable array allowed. The PDF is followed.
4. **AI policy.** The rules allow AI for "debugging and understanding errors, not for generating your data structures". They don't clearly allow it to write the rest of the app. The README says exactly what Claude wrote. **Ask your TA whether that is acceptable.**
5. **The approved project was the VectorDB.** This is a music app built on it, so the TA should confirm the change of application in writing.
6. **Gemini.** The guide uses it; your brief removes it. Removed.
7. **`message_requests.bin`, `artists.bin` and the rest of your file list** all exist, plus 10 more for features that needed their own.
8. **Ports.** The PDF suggests 8080 open on Tier 2. HTTPS uses 443 and keeps 8080 private, which the PDF also allows ("only the ports you need").
9. **"Ad-free" as a Premium benefit.** There are no ads, so it isn't claimed. Paid plans raise limits.
10. **Marks.** The PDF says a missing item "costs its share of the 40 marks" but the table gives the checklist 30. Ask which is right.
