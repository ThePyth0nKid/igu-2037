<p align="center"><img src="../bilder/ablauf.en.webp" width="100%" alt="A human has the last word. Three AI roles: one builds, one checks, the red team breaks things."></p>

# How we work

*[Auf Deutsch lesen](LIESMICH.md)*

One human, Nelson, decides. We build with AI agents, each with a fixed job.

| Role | does | must not |
|---|---|---|
| **Nelson** | decides, plays every version, signs off | |
| **Director** | plans, writes down the moments of the game, hands out work | build in Unreal |
| **Build** | writes the code, the only role in the editor | check its own work |
| **Checker** | runs the tests, reads reports, watches clips | change anything |
| **Red team** | tries to break the finished piece | |
| **The stranger** | sees only pictures or text and retells what it understood | learn anything beforehand |

Every role except Nelson is an AI agent, the stranger too. Where real people test, it says so.

<h2><a id="four-rules"></a><img src="../bilder/look/prozess-liesmich-gruen.en.webp" width="100%" alt="Four rules: 1. Done is what the test report and the clip show. 2. Every test comes with a sabotage. 3. Grey first, then beautiful. 4. Green does not mean good."></h2><!-- ## Four rules -->

1. If the report is missing, the test has failed.
2. We plant the bug on purpose. If the test stays green, it is useless. As of 20 December 2026 there are 33 tests and 38 sabotages, and each one is caught by exactly its own test.
3. Blocks at the right size with real controls, until a stranger understands it.
4. Whether something feels right is decided by a human. Why is in the [diary](TAGEBUCH.en.md).

<p align="center"><img src="../bilder/zahlen.en.webp" width="100%" alt="33 tests, 38 bugs planted on purpose, 38 of them found, 27 traps written down. As of 20 December 2026."></p>

<h2><a id="gates"></a><img src="../bilder/look/prozess-liesmich-1.en.webp" width="100%" alt="Gates"></h2><!-- ## Gates -->

| Gate | Nelson gets | and decides |
|---|---|---|
| Story | the text | this is how we build it in grey |
| Grey | a game you start with a double click | does it make sense, is it fun? |
| Strangers | numbers and recordings of six real people | keep, change, cut |
| Look | pictures with a price | spend money or not |
| Public | a checklist | yes or no |
