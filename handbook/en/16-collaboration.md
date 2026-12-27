# Working Together

Someone else can work on a custom game's rules and play them, without the machine and without
installing Visual Pinball X: VPX runs in their browser.

They need two things from you:

- **The rules**, from a private git repository. Everyone changes them there.
- **The table**, as a small file you pass on yourself. It is not in the repository.

`File -> Work on Rules Together...` leads through the steps below, with a button for each. The tool
runs no git and signs in nowhere.

## Setting it up

1. **Project folder:** the project has to be one, with each rule in a file of its own. If it is
   not, `Save As Project Folder...`.
2. **Private git repository:** a project already in one with a remote `origin` shows its address.
   Otherwise:
   - `New Repository on GitHub...` opens GitHub. Choose **Private**, and leave the repository
     empty.
   - Put its address into the field, and run the commands shown below it, or do the same with
     GitHub Desktop.
   - `tables/` never gets into the repository. Look at what else is there before the first push,
     manuals and media in the project say.
3. **Invite:** `Invite on GitHub...` opens the page where you add people by their GitHub name.
   They can read and change the whole project.
4. **The table:** choose the variant, and `Make the Table Package...`. `Without packs` leaves out
   the PUP and AltSound packs, which working on the rules does not need. Pass the zip on
   yourself, through your cloud storage say. Tables and media are often the work of others: ask
   before you pass them on.
5. **Try it:** do once what the others will do (next section).
6. **Pass it on:** `Copy the Text` copies a guide for the others, with the repository's address.
   Put the link to the table package in.

The table package needs a new version only when the table, the wiring or the scoreboard changed.

## Working on the rules

In Chrome or Edge:

1. Clone the repository, and download the table package. Leave it zipped.
2. Open [VPX in the browser](https://ppuc.github.io/vpinball-web/).
3. `PPUC rules from a project`: choose the repository's folder. The page plays the variant's rules
   from it instead of those in the package. Nothing is uploaded.
4. `Open table file`: choose the package. `5` is a coin, `1` starts a game.

To change a rule:

1. Pull first, to have the newest rules.
2. Change the rule's `.lua` file in `project/rules` and save it. The config tool works too, and is
   the way to add a rule.
3. Leave the table. `PPUC rules again` takes the project once more, then open the table again.
4. Commit and push.

Firefox and Safari read the folder once: choose it again after a change.

## Getting the changes

Pull, with the project open or not. The tool notices the changed files and reads the project
again ([Project Files](02-project-files.md)). Look at the checks in Issues before the rules go to
the machine.
