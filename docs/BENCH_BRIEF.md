# Bench brief for a session running on Bruce's laptop

Read CLAUDE.md first (rules, status). This session has the radio on USB; the
cloud sessions did not. Everything in this repo is PC-tested only: **nothing
of ours has run on a radio, and nothing goes on the air until checked at low
power into a dummy load (deviation and spectrum).**

Order of work:
1. Clone va3bpf/Open705 (develop) next to this repo, build with
   `python3 build.py` and its pinned toolchains. Do NOT write the radio's
   flash or EEPROM without Bruce saying so for that step; do not post to or
   push to va3bpf/Open705.
2. With stock Open705 on the IC-705: check existing digital voice at low
   power into a dummy load (proves the setup).
3. Find the KEY jack pins; check whether keying also switches the T/R relay
   (CW keyer, `crates/cw`).
4. Measure the receive audio feed (`scope_audio_sample`, remote-audio feed):
   level, squelch behaviour, AGC, with SSB data audio. Then try our decoders
   on it in place (detector, CW, RTTY, WSPR, FT8, SSTV): none has seen real
   receiver audio except a few survey files.
5. USB debugging/logging of the above; report findings in docs/, one concern
   per commit, push to bwattendorf/shackbox-modes (private).

Part 97 licence privileges are the operator's responsibility (docs/PART97.md).
