# Changelog

All notable changes to this project are documented here. Each version
links to its full release notes on GitHub.

The format is based on [Keep a Changelog](https://keepachangelog.com/).

## Unreleased

- A setting changed at the moment when the app looked through its settings, which it
  did every 30 seconds, could take 20 seconds or more to save, and the app stood still
  that long. The app no longer looks on a timer: the camera tells it about each change.

## 1.106.6-1 - 2026-12-23

- Changes to the app; still upstream 1.106.6.
- **Security:** another website could change the app's settings through the
  browser of somebody who was logged in to the camera. Changes now need the
  header `X-Tailscale-Action`, which other websites can't send. Scripts that change
  settings through `api/` must send it too, with any value.
  The camera's own API can still be misused this way, which Axis
  [can't change](https://www.axis.com/files/faq/Advisory_Cross-Site_Request_Forgery.pdf):
  don't open other websites while logged in as an administrator.
- ACAP 3 package: the log panel in the settings page shows the app's log again. AXIS OS 9.80 lists only log lines that carry a process ID, which the start script's lines did not.
- Stopping the VPN process now signals its whole process group (the child is started with setpgid, the bridge uses kill(-pid)), so helper processes are not left running after a stop or restart, as in the OpenVPN and OpenConnect apps.
- The config file with the auth key is now created owner-only (0600) from the start, instead of being tightened after it is written. A file left by an older build is tightened on the next write.
- The auth key is now a password parameter and is write-only: the settings page, `param.cgi` and the settings API no longer show it (the API reports `AuthKeySet` instead). Saving with the field blank keeps a saved key; the new **clear** button next to the field removes it.
- A setting changed through the camera's own API (`param.cgi`) in the moment the
  app starts is now used about 5 seconds later. Before, the app could miss it
  and work with the old value until its next restart.
- New look for the app's page, like Event Engine and the camera's own pages: a
  menu on the left (Connection, Settings, Log), the state of the VPN always at
  the top, and a layout for phones. All settings and functions are the same,
  also in the ACAP 3 build.
- Update check: it compares versions like 1.2.3-1 and 1.2.3-2 correctly, takes the
  installed version from the camera, asks GitHub at most once a day, and a version
  can be dismissed.
- The menu can be reduced to its icons, with the button at the left of the header.
- Asked to stop while it was still starting, as right after an update, the app
  could miss that and stop only after up to 90 seconds. It now stops at once.
- Opened right after a start, the page could say that no key or password was saved. It now asks
  the app again until it answers.
- After an update, the browser fetches the page's new style and script files by itself.
  Before, it could go on using the old ones, and the page looked wrong until a forced refresh.

## 1.106.6 - 2026-12-15

- Update to upstream 1.106.6.
- Settings changed in quick succession no longer leave the app stopped for 30 s on slow devices (such as the AXIS D4100-E). A restart now waits for the previous tailscaled to exit before starting a new one; before, the new one could find the HTTP proxy port still in use and give up.

## 1.106.5 - 2026-12-12

- Update to upstream 1.106.5.

## 1.106.4-1 - 2026-12-06

- Changes to the app; still upstream 1.106.4.
- ROOT variants: Advertise Routes (subnet router) works. AXIS OS's `iptables` lacks the MASQUERADE and mark extensions tailscaled uses to NAT routed traffic, so replies from the LAN never came back; the ROOT packages now include a full `iptables` (1.8.13, GPL-2.0, unmodified) and load the kernel modules it needs.
- Declared minimum AXIS OS (`compatibleOsVersions`) lowered from 12.10.68 to 11.11, the oldest AXIS OS the app is device-tested on. AXIS OS before 12.10 ignores the field; on 10.x the settings page cannot reach the app (reverse proxies need 11.8 or later).

## 1.106.4 - 2026-12-04

- Update to upstream 1.106.4.

## 1.106.3 - 2026-12-03

- Update to upstream 1.106.3.

## 1.104.7-1 - 2026-11-30

- Changes to the app; still upstream 1.104.7.
- **Known issue (non-ROOT variants):** devices on your tailnet can reach the
  camera's loopback-only HTTP and SOCKS5 proxies and read the app's settings
  through its Tailscale IP. Restrict access to the camera with Tailscale ACLs
  until this is fixed (see Ports & security in the README).
- Settings can no longer hold a line break, whoever set it (settings page,
  API or `param.cgi`): the app removes it within 30 s. AXIS OS cannot read a
  line break back from a setting, so the next install or upgrade failed,
  AXIS OS removed the app, and installing it again could fail the same way.

## 1.104.7 - 2026-11-13

- Update to upstream 1.104.7.
- Fix HTTPS over the tailnet on AXIS OS 13. In userspace mode tailscaled hands
  connections to the camera's Tailscale IP to `127.0.0.1`, which the OS 13 web
  server answers in plain HTTP on every port, 443 included. The app now serves
  port 443 from `[::1]` with `tailscale serve`, which reaches the camera's
  HTTPS listener on every AXIS OS version.

## 1.104.6 - 2026-11-11

- Update to upstream 1.104.6.
- New **Exit Node** setting, with an **Allow LAN Access with Exit Node**
  toggle that is on by default. Replaces setting an exit node by hand over
  SSH, which did not survive a restart
  ([#24](https://github.com/Mo3he/Axis_Cam_Tailscale/issues/24)).
- Fix: turning **Accept DNS** off now stops the tailnet from taking over
  `resolv.conf`. Both `--accept-dns` and `--accept-routes` are now always
  passed explicitly. If you rely on tailnet DNS (MagicDNS names) and had
  Accept DNS off, turn it on after upgrading
  ([#18](https://github.com/Mo3he/Axis_Cam_Tailscale/issues/18)).
- New **Send Diagnostic Logs to Tailscale** toggle, on by default. Turning it
  off stops tailscaled keeping up to 50 MB of upload logs on the camera
  ([#9](https://github.com/Mo3he/Axis_Cam_Tailscale/issues/9)).
- Fix: saving settings shortly after the local proxies were used no longer
  fails with "port already in use" and leaves the tunnel down for up to a
  minute. The port check now only counts listening sockets, not the
  connections proxy clients leave behind.

## 1.104.5 - 2026-11-03

- Update to upstream 1.104.5.

## 1.104.4 - 2026-10-28

- Update to upstream 1.104.4.

## 1.104.2 - 2026-10-21

- Update to upstream 1.104.2.

## 1.104.1 - 2026-10-08

- Update to upstream 1.104.1.

## 1.102.5 - 2026-10-06

- Update to upstream 1.102.5.
- Security: settings values are no longer executed as shell code. A value
  containing `$(...)` (for example in AdvertiseRoutes) used to run when the
  app started, as root in the `_root` variant. Values are now passed literally.
- AdvertiseRoutes now accepts spaces after commas (`a/24, b/24`); previously
  that dropped every route.

## 1.102.4 - 2026-09-11

- Update to upstream 1.102.4.

## [1.98.9-Signed] - 2026-07-21 - Tailscale VPN 1.98.9 (Signed)

- Packages are now signed with the Axis ACAP signing service and install
  normally on AXIS OS 12.10 and later.
- Vendor updated to `moshe@mohome.net` with the registered vendor ID.
- `root` and `acap3` variants remain unsigned (manifest schema v1.x).
- Upgrading from an earlier unsigned version can fail with "Couldn't
  install: app" (device log: "Vendor ID in manifest does not match the
  vendor ID of the previous version"). Back up your config, uninstall the
  old version, then install this one.

## [1.98.8-2] - 2026-07-03 - Tailscale VPN 1.98.8-2

## [1.98.8-subnet-routing] - 2026-07-01 - Tailscale VPN 1.98.8 - Subnet Routing

## [1.98.8] - 2026-06-30 - Tailscale VPN 1.98.8

## [1.98.4-statusfix] - 2026-06-16

## [1.98.4-dns-routes] - 2026-06-10 - Tailscale VPN v1.98.4 - Accept DNS & Routes toggles

## [1.98.4] - 2026-06-02 - Tailscale VPN 1.98.4

## [1.98.3] - 2026-05-22 - Tailscale VPN 1.98.3

## [1.98.2] - 2026-05-19 - Tailscale VPN 1.98.2

## [1.96.4-dns-routes] - 2026-05-12 - Tailscale VPN v1.96.4 - Accept DNS & Routes toggles

## [1.96.4-r3] - 2026-04-17 - Tailscale VPN v1.96.4-r3

## [1.96.4-r2] - 2026-04-17

## [1.96.4-proxy] - 2026-04-14 - Tailscale VPN 1.96.4 - Proxy Support

## [1.96.4] - 2026-03-28 - Tailscale VPN 1.96.4

## [1.96.2] - 2026-03-19 - Tailscale VPN 1.96.2

## [1.94.2] - 2026-02-26 - Tailscale VPN 1.94.2

## [1.94.1] - 2026-01-28 - Tailscale VPN 1.94.1

## [1.92.5] - 2026-01-07 - Tailscale VPN 1.92.5

## [1.92.3] - 2025-12-17 - Tailscale VPN 1.92.3

## [1.92.1] - 2025-12-15 - Tailscale VPN 1.92.1

## [1.90.9] - 2025-11-26 - Tailscale VPN 1.90.9

## [1.90.8] - 2025-11-20 - Tailscale VPN 1.90.8

## [1.90.6] - 2025-11-03 - Tailscale VPN 1.90.6

## [1.90.3] - 2025-10-28 - Tailscale VPN 1.90.3

## [1.90.2] - 2025-10-27 - Tailscale VPN 1.90.2

## [1.90.1] - 2025-10-23 - Tailscale VPN 1.90.1

## [1.88.3] - 2025-09-29 - Tailscale VPN 1.88.3

## [1.88.1] - 2025-09-15 - Tailscale VPN 1.88.1

## [1.86.2] - 2025-08-27 - Tailscale VPN 1.86.2

## [1.84.0] - 2025-05-26

## [1.82.0] - 2025-04-11

## [1.80.3] - 2025-03-24

## [1.78.1] - 2025-01-13

## [1.76.1] - 2024-10-24

## [1.72.1] - 2024-08-26

## [1.68.1] - 2024-06-27

## [1.62.0] - 2024-03-23

## [1.60.0] - 2024-02-21

## [1.56.1] - 2024-01-17

## [1.54.0] - 2023-11-28

## [1.52.0] - 2023-11-01

## [1.50.1] - 2023-10-16

## [148.2] - 2023-09-13 - Version 1.48.2

## [1.44.0] - 2023-07-04

## [138.4] - 2023-04-17 - V1.38.4

## [1.34.0] - 2022-12-19

[1.98.8-2]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.98.8-2
[1.98.8-subnet-routing]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.98.8-subnet-routing
[1.98.8]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.98.8
[1.98.4-statusfix]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.98.4-statusfix
[1.98.4-dns-routes]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.98.4-dns-routes
[1.98.4]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.98.4
[1.98.3]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.98.3
[1.98.2]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.98.2
[1.96.4-dns-routes]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.96.4-dns-routes
[1.96.4-r3]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.96.4-r3
[1.96.4-r2]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.96.4-r2
[1.96.4-proxy]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.96.4-proxy
[1.96.4]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.96.4
[1.96.2]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.96.2
[1.94.2]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.94.2
[1.94.1]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.94.1
[1.92.5]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.92.5
[1.92.3]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.92.3
[1.92.1]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.92.1
[1.90.9]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.90.9
[1.90.8]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.90.8
[1.90.6]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.90.6
[1.90.3]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.90.3
[1.90.2]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.90.2
[1.90.1]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.90.1
[1.88.3]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.88.3
[1.88.1]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.88.1
[1.86.2]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.86.2
[1.84.0]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.1.84.0
[1.82.0]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.1.82.0
[1.80.3]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.1.80.3
[1.78.1]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.1.78.1
[1.76.1]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.1.76.1
[1.72.1]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.1.72.1
[1.68.1]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.68.1
[1.62.0]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.1.62.0
[1.60.0]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.1.60.0
[1.56.1]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.56.1
[1.54.0]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.1.54.0
[1.52.0]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.1.52.0
[1.50.1]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.50.1
[148.2]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.148.2
[1.44.0]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.1.44.0
[138.4]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v.138.4
[1.34.0]: https://github.com/Mo3he/Axis_Cam_Tailscale/releases/tag/v1.34.0
