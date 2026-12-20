<p align="center"><img src="../bilder/banner-tagebuch.en.webp" width="100%" alt="Build diary: what went wrong, too."></p>

# Build diary

*[Auf Deutsch lesen](TAGEBUCH.md)*

Newest first. This is also where we write down what didn't work.

<h2><a id="19-dec-2026--green-is-not-good"></a><img src="../bilder/look/prozess-tagebuch-1.en.webp" width="100%" alt="19 Dec 2026 · Green is not good"></h2><!-- ## 19 Dec 2026 · Green is not good -->

**In the morning there was a plan, in the evening somebody runs.** The project is set up from scratch, starts with a double click without the editor, and an autopilot runs the test track on its own.

### The figure that floated
Every test was green, and the figure stood 2 cm above the ground. The test had measured an invisible capsule, not the feet. (Trap 150)

### The block at three metres
An agent was given the job: break it. It replaced the figure with a block and left three metres of floor. The test reported: all fine. It had taken its measurements from the very floor it was supposed to check. Since then every finding gets its own sabotage. By the evening all 25 tests had one. (Trap 155)

### The puppet on a string

<p align="center"><img src="../bilder/vorher-nachher.webp" width="100%" alt="On the left the sprint before, all tests green. On the right after, the arms are recalculated."></p>

The free sprint animation was built in, measured and green in every test. Nelson took a look:

> "That looks a bit weird, like a puppet on a string."

He was right. In the clip the arms never swung forward. Now the game calculates them itself, in time with the opposite leg. An AI agent with no prior knowledge saw both versions and called the old one a "puppet on a string". (Trap 167)

### And then the hands
New version, everything green again. Nelson:

> "He has to hold them properly, like a sprinter, straight, not so weird, as if he were holding something."

Nobody had measured the hands. Models for the next version: two sprinters on video, one from a film, one from a stadium in slow motion, both only watched and used as a measure for the posture. No picture and no motion data from them is in the repo. On the first attempt the chest was then too still, and two AI agents picked the old version blind. Now it turns 24 instead of 63 degrees, and the hands are open. A third agent found the new one slightly better from behind and the old one better from the side. 25 tests at three frame rates are green, 31 planted bugs get caught. Whether it looks good is for Nelson to say, not the test.

### What else was decided
- **Open, including the process.** Nelson: "We'll make the whole process public."
- **Motion from a free source.** Quaternius, CC0. According to Epic, Epic's own collection contains more, such as starting, stopping and turning. But it is not allowed in an open repo.
- **You earn your speed.** Untrained, you run 7 m/s, fully trained up to 10 for a while.
- **The first hour exists as text.** 18 moments, six of them written out precisely enough to build.
