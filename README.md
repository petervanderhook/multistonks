# Multistonks

A multiplayer mod for STONKS-9800 on Windows. Currently in development.

**[Download build 213 for Windows x64](https://github.com/petervanderhook/multistonks/releases/download/friend-test-213/MultiStonks-friend-test-213-win-x64.zip)** · [Setup and build instructions](tools/distribution/README.md)

All players need MultiStonks 213 and STONKS-9800 0.11.0.5 on Steam or GOG.
Build 213 installs separately in `%LOCALAPPDATA%\MultiStonks-01105`.

Extract the full ZIP, run `Multistonks.exe`,
and select your supported game installation. Keep the same build on all PCs.
Setup offers a desktop shortcut and immediate launch. Click **Play** to create
a first multiplayer profile automatically. For LAN play, the host selects
**All interfaces**. Guests enter the host's IPv4 address and port in **Join**.
Anyone who can reach the port can claim a free slot. Use a trusted network.
First connections are encrypted but unauthenticated. Use **Load Game** and
the same profile to return to an existing character.

The launcher remembers the last profile you created or played. Each world has its own player identity, even when the host reuses an IP and port.

If you quit before picking a save slot, reopen the same profile and join the same IP and port to finish character setup. For a different world, select **New profile** in the launcher. Use **Load Game** for an existing character.

New hosts default to **200 players** including the host. Smaller groups can choose 3, 4 or 8. Existing hosts keep the limit stored with their world. The 200-player setting is experimental. Full live capacity has not been tested.

Use **GitHub updates** in the installed launcher for signed private releases. See the [setup instructions](tools/distribution/README.md) for token permissions.

Build 209 added calendar conversion for guests in other time zones and retries interrupted connections for up to 30 seconds. If recovery fails, follow the in-game prompt to restart and load your character. Two-PC LAN recovery and internet play still need verification.

Targets Steam 0.11.0.5 and GOG 0.11.0.5. The development build includes Host/Join,
encrypted direct-IP sessions, native character/perk selection,
shared clock and market snapshots, and initial trade and character persistence.

In Load Game, Wi-Fi marks a multiplayer save. A gold crown beside it means
you hosted that world. Singleplayer saves have neither icon. The same symbols
appear beside individual autosaves.

The current target is a private friends-only MVP: the host coordinates the shared
clock, market and limited inventory; each client owns its character and reports
its locally calculated finances. Server-side anti-cheat and recomputing every
player's finances are not MVP requirements. Authentication, encryption, bounded
messages and separation of players' identities remain required.

Local Steam/GOG playtests have exercised separate native characters and perks,
shared daily progression, stock purchases and sales, a loan and monthly repayment,
same-character rejoining, and restoring a hosted world after a complete shutdown.
Bankruptcy and replacement creation have run while the other player continued.
Overlapping orders for the last available share allocated it to one player.
Native stock orders now save the character before escrow and after resolution.
A forced client-process death after the purchase save committed restored the same
character, cash and holdings without another receipt. Earlier interrupted-order
boundaries remain unqualified.

Short selling uses the native Exchange once a character unlocks it. Trade one
company per Deal. Borrowing creates personal debt and leaves owned shares
unchanged. To return shares, buy any you need on the regular Exchange first.
Returning shares reduces both the character's holdings and the shared allocation.
Open shorts and partial returns persist across rejoining. Short positions during
company removal and interrupted returns still need testing.

The Exchange's Commodities tab uses the host's prices. Use the native + and -
buttons to combine purchases and sales in one Deal. The game applies commissions
and saves each character's cash and inventory separately. Finish any pending
stock order before placing a commodity order.

In Facilities, the host shares 24 car listings and 20 artworks. Use the native
purchase buttons, including Buy all. The host reserves the selected listings
together before the buyer spends money. If a price or listing changes, check
the current offer and try again. The buyer saves their cash and inventory
before reporting the sale. Both players should use the same mod build.

Shop reservations and completed sales persist in the host's world database.
If a player disconnects during checkout, their next verified character load
settles the items saved with the purchase and releases the unpaid items.
Until then a pending listing can stay reserved. A new listing in the same
slot remains available. Local Steam/GOG tests covered disconnects before
payment and after saving, plus a host restart with a pending reservation.
An abrupt host failure during a database write still needs testing.

Back up the multiplayer profile before upgrading. This build upgrades the
world's shared inventory database to schema 6. Older builds cannot open it.

On Charts, select ¥ beside Filters to see historical prices. The % view shows
returns from the beginning of each range, so every line starts at 0%. New
multiplayer profiles default to ¥. Reinstalling preserves your selection.

This remains a development build. Complete world/event synchronization, remaining
economy and activity coverage, interrupted-transaction recovery, social/voice,
capacity and network validation, and release installation qualification remain work.
This repository contains mod source; original game files, credentials, saves and
local test diagnostics are excluded.

The Windows installer/launcher prototype is in `tools/distribution`. Its local
Steam/GOG checks cover separate installation, profile preservation across removal
and reinstall, changed-file preservation, and rejection of altered packages and
unsafe removal metadata. Native startup has reached the Multiplayer menu and Host
configuration from installed copies. This does not qualify a release or replace
the connected gameplay and recovery gates.
