---
title: "Security"
description: "What protects a connection, who can do what, and where the protection ends."
type: security
---

## Between the two computers

Picture, input, clipboard, files and sound travel inside one end-to-end encrypted session. The keys are made by the two computers. The platform helps them find each other, and a relay forwards packets when no direct way exists; neither holds a key, so neither can read or change what passes.

## Who gets in

There are four ways in:

- **Your account.** Computers signed in to your account. You can still require the access password from them; if you set one, that is the default.
- **An access password** you set. It is checked with a method (CPace) that never sends the password and gives an eavesdropper nothing to try guesses on.
- **A temporary code.** It works once and changes after ten minutes.
- **Your yes.** You see who is asking and choose what they may do.

Wrong passwords are counted per device and in total, and the count survives a restart.

## What they may do

Looking, controlling, clipboard, files and sound are separate permissions. Terminals, port forwarding, the privacy screen and power controls are off until you turn them on at that computer, and are only for those who came in by your account or the access password. Someone with a temporary code never gets them.

## What you see

A mark stays on the screen while anyone is connected, with a button that ends the connection. Connections are recorded on that computer for 90 days.

## Where it ends

- Someone who has your access password can do what you allowed it to do. Pick a long one.
- A program already running with administrator rights on either computer can see what is on it. YRemote cannot protect against that.
- The platform knows which devices are yours and when they connect to each other. It does not know what they do.

## Read for yourself

The [second security review](https://github.com/yaibest/yremote/blob/master/docs/security-review-2.md) lists what was found, what was fixed and what remains (in Chinese). To report a problem privately, use [GitHub’s security page](https://github.com/yaibest/yremote/security).
