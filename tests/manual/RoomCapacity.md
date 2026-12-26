# Public room capacity

Check both Windows standalone and VST3. Refresh the directory after each change.
Use a local response fixture for full rooms. No live connections are needed.

| Ninbot endpoint | user_max | user_limit | Listed users | Expected | Enter |
|---|---:|---:|---|---|---|
| ninbot.com:2053 | 6 | 6 | 4 players | 4/5 | enabled |
| ninbot.com:2053 | 6 | 6 | 5 players | 5/5 | disabled |
| ninbot.com:2053 | 6 | 6 | 4 players and ninbot_ | 4/5 | enabled |
| ninbot.com:2053 | 6 | 5 | 4 players | 4/5 | enabled |
| ninbot.com:2053 | 6 | 6 | empty | 0/5 | enabled |
| ninjamer.com:2049 | 8 | 8 | empty | 0/7 | enabled |
| live.ninjamer.com:2049 | 8 | 8 | empty | 0/8 | enabled |
| mutantlab.com:2049 | 6 | 5 | empty | 0/5 | enabled |

Repeat with numeric and string limits. For Cockos text, verify that five
connections including ninbot_ on a six-slot server still display 4/5.
