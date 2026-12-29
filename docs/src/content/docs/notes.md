---
title: Procedures and notes
description: Local procedures for the runway in use, and notes of your own.
---

**Notes** shows the local procedures that apply to what you have chosen, with the most specific first. The number is how many there are.

![The notes for runway 22L at EKCH](../../assets/notes.png)

Only EKCH has procedures so far. The other airports are ready for them.

## Add your own notes

1. Choose the airport, and a runway if the note is only for that runway.
2. Click `+` in the notes header.
3. Type the note and press Enter.

Put a `|` after a title to make it bold: `Tower handoff | 6 NM`.

![An own note, marked with a blue line](../../assets/own-note.png)

Your notes have a blue line. Click one to change it, or clear the text to delete it.

To edit them all at once, choose **Edit my notes in Notepad** in the menu. Start each group with the airport, then the runways and approach types it applies to:

```text
[EKCH]             whole airport
[EKCH 22L 22R]     these runways
[EKCH 22L ILS]     this approach only
Title | The text below it
# A comment
```

Save the file and the changes appear within a few seconds.

## Suggest a procedure for everyone

The shared procedures are in [`data/procedures.txt`](https://github.com/bjerrecs/ekdk-controller-pack/blob/main/data/procedures.txt), in the same format. Propose a change there on GitHub. It reaches everyone with the next version.
