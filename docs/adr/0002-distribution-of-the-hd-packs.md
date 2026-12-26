# ADR 0002: How players get the HD packs

Status: **proposed** on 2026-12-26, waits for the maintainer ([issue 11](https://github.com/deadeye636/DivineDivinity/issues/11)). This is no legal advice.

## Question

The renderer can be published, it is our own work. The HD packs are calculated from the graphics of the game, which belong to Larian Studios. How do players get them?

## What is known

- **Fan content policy of Larian** ([text](https://larian.com/fan-content-policy), as of 2025-07-31, read on 2026-12-26). It covers mods of all Larian games except Baldur's Gate 3 and names textures as an
  example. Mods must be free and need a note that Larian has nothing to do with them. Rights in everything derived from the game stay with Larian.
- **Section 4.5 of the same policy** forbids to "prompt or train generative AI tools using Larian Studios IP". Our textures were enlarged by neural networks (Remacri, NMKD Superscale). Whether an upscaler
  counts as such a tool is not said. Larian could see published packs as a violation.
- For doubtful cases the policy names an address for questions and says that no answer is no approval.
- **Licence of the GOG version** (`EULA.txt`): personal, non-commercial use, no distribution of the program.
- **Size:** 50 GB, of which 31.6 GB are the layers of the player figures and 12.2 GB the animations.
- **The packs compress well.** Random samples with LZMA shrink to 19 % (figures), 37 % (animations), 50 % (objects), 66 % (roofs) and 71 % (floor). Estimated from that, a download would have around 15 GB.
- **GitHub releases** take files up to 2 GiB each, up to 1,000 per release, without a limit on the total or the traffic
  ([documentation](https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases)).
- **Without packs** the setup already gives the full resolution, zoom, all effects, smooth motion and the settings; only the textures are the original ones (since 2026-12-26).

## Options

| | A: ask Larian, then publish | B: players calculate the packs themselves | C: publish without asking | D: no packs at all |
|---|---|---|---|---|
| Rights | clear, if they agree | nothing of the game leaves our hands, but the same section 4.5 concerns the player | open, may be taken down | clear |
| For the player | one download of about 15 GB | a fast graphics card and many hours: 115 hours were estimated for the figures alone on an RTX 3050 Ti | as A | original textures |
| Work for us | a mail, packing, a loader in the setup | a guided tool with an upscaler and its models, whose licences have to be checked | as A | none |
| Risk | no answer | few will do it | the repository and the good will of Larian | the main feature stays with us |

## Proposal

**A, with D until there is an answer.**

1. Publish the setup without packs. It works on its own.
2. The maintainer asks Larian for a written permission. Draft below.
3. If they agree: pack every `.ddhd` with LZMA in parts below 2 GiB and attach them to a release. The setup offers three sizes, downloads the parts, checks their SHA-256 and unpacks them:
   world without animations (about 4 GB), with animations (about 8 GB), everything with the player figures (about 15 GB). The packs are separate files already, and a missing one falls back to the original.
4. If they refuse or do not answer: B stays open as it is today, a guide for those who can. C is ruled out.

Not worth the effort now: a pack with textures twice instead of four times as large. It would save three quarters, but compression alone saves about 70 % without any loss.

## Draft of the question to Larian

> Hello,
>
> I am working on a free, unofficial renderer for Divine Divinity (2002). It makes the GOG version run at today's resolutions, with zoom and new light effects. Players need their own copy of the game. The
> source code is public under the MIT license and contains no game files.
>
> For the renderer I have enlarged the original graphics four times with image upscalers (ESRGAN type neural networks). These textures are derived from your work, and section 4.5 of your fan content policy
> mentions generative AI tools. Before I publish anything I would like to ask:
>
> 1. May I offer these enlarged textures as a free download, for owners of the game only, with a note that the project has nothing to do with Larian Studios?
> 2. If not in this form, is there one you would agree to?
>
> I will not publish the textures without your permission.
>
> Thank you for the game, and kind regards
