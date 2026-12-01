# Working As A Team

Several people can work on one game at the same time, each in a copy of the project. What one
changes goes to the others as shared changes, which they merge into their copies. The team shares
them, and its claims (who works on what), through a private GitHub repository or through a folder
all of you can reach: a network drive, a synced cloud folder. The project itself goes to the
partners once. This follows the team projects of PPUC Colorizing DMD.

## Signing in to GitHub

`Team -> Sign In To GitHub...` shows a code and opens GitHub's page in the browser (the code is on
the clipboard too). Enter it there and allow the PPUC Config Tool access. The tool never sees your
password; it keeps the access GitHub gives it until `Team -> Sign Out`. The menu then says
`Signed In As <login>`. A team on a shared folder needs no GitHub account.

## Starting a team project

Open the game and choose `Team -> Start Team Project...`:

- `A GitHub repository`: the organization it goes to (empty for your own account), its name, and
  your partners' GitHub logins. The tool creates a private repository and invites the partners.
  It holds the claims and the shared changes, never the project.
- `A shared folder`: your name in the team, your partners' names, then the folder.

The project is saved as a team project. Give your partners the saved project file once: it is the
state everyone starts from. On GitHub, a partner opens it signed in, and the copy is theirs; on a
shared folder, they choose `Team -> Work As...` with their own name.

## Sharing and merging

- `Team -> Share My Changes...` saves the project, asks for a short note for the partners, and
  puts everything you changed since the last merge into the shared folder: boards, devices, LEDs,
  effects, rules, and the game's settings (the settings count as one part).
- `Team -> Merge Changes...` takes in the partners' shared changes, oldest first. What only a
  partner changed is taken; what they added comes in; what they deleted goes. When you and a
  partner changed the same part, the merge asks which to keep, with your version, theirs and the
  one before both changes side by side: `Keep mine` or `Take theirs`, or `All Mine`, `All Theirs`
  for every row. What you keep of yours goes to the partner with your next shared changes.
- The menu says how many shared changes wait: `Merge Changes (2)...`.

The project is saved before sharing and merging, and after merging. A merge cannot be undone:
`Undo` stops at it.

After a merge, check the `Issues` panel: two people can each add a switch 23, or put two parts on
one connector, and only the merged game shows it.

## Claims

Your first edit of a part claims it, saved or not: the partners cannot change it until they have
merged your version. Trying it says who works on it since when. The claims are kept in step in the
background, every 15 seconds and a moment after an edit; `Team -> Refresh Claims` does it now.

`Team -> Reserve Selected` claims a part before you change it, with everything that belongs to it:
reserve a board and its devices are yours ("I am wiring board 3"). `Release My Reservations` gives
them back. A claim ends when your change has reached every partner.

## The history

`Team -> History...` lists the changes shared and merged in this copy, newest first: who, when,
their note, and what they added, changed and deleted.

## What is not shared

ROMs, translites, music and packs are not part of shared changes: give the partners the project
file again when they change.
