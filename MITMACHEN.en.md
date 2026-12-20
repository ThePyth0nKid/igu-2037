<p align="center"><img src="bilder/banner-mitmachen.en.webp" width="100%" alt="Join in: breaking things is a job. On the right, two robots put up a mast."></p>

# Join in

*[Auf Deutsch lesen](MITMACHEN.md)*

The project is just starting. What helps most right now: build it on your machine and tell us where it gets stuck. Nobody but us has tried yet.

<h2><a id="how-a-contribution-gets-in"></a><img src="bilder/look/mitmachen-gruen.en.webp" width="100%" alt="How a contribution gets in: 1. Take a task or open one. 2. Keep it small. 3. Run the tests. 4. Plant a bug of your own."></h2><!-- ## How a contribution gets in -->

1. Write in an issue what you are planning before you put a lot of time into it.
2. One thing per pull request.
3. Run `python werkzeug/igu.py test`, without characters with `--ohne-figuren`, and attach the output. Take out your user name and private paths first, the reports contain them.
4. Whoever adds a new check also adds a sabotage, a deliberate bug the test has to catch. Why is explained in [prozess/FALLEN.md](prozess/FALLEN.md) under 155 (German).

<h2><a id="what-it-needs-to-say"></a><img src="bilder/look/mitmachen-1.en.webp" width="100%" alt="What it needs to say"></h2><!-- ## What it needs to say -->

- **Origin:** What is yours, what is someone else's, under which licence? With `git commit -s` you confirm that you are allowed to contribute it ([Developer Certificate of Origin](https://developercertificate.org/)). This makes your name and email address public, GitHub's noreply address works too.
- **AI:** Say whether an AI helped you and with what. That is allowed. We work that way ourselves.

<h2><a id="what-we-do-not-accept"></a><img src="bilder/look/mitmachen-2.en.webp" width="100%" alt="What we do not accept"></h2><!-- ## What we do not accept -->

- Code or files from Epic's templates, from Fab, Megascans or MetaHuman
- GPL and CC BY-SA
- Characters based on real people without their written consent. Only we draw the caricatures of the powerful
- Guns, violence against people, instructions for damaging real cameras

We only run other people's `.uasset` files, `*.Build.cs`, `.uproject` and Python scripts in a separate environment. Expect that to take a while.

<h2><a id="found-a-security-hole"></a><img src="bilder/look/mitmachen-3.en.webp" width="100%" alt="Found a security hole?"></h2><!-- ## Found a security hole? -->

Please do not open a public issue. Report it on GitHub under **Security → Report a vulnerability**, then only we can see it.
