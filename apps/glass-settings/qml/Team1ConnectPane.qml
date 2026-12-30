
import QtQuick
import QtQuick.Window
import QtQuick.Shapes
import GlassUI
import GlassSettings
// Team1 Connect: Wi-Fi, Bluetooth, Network, VPN, Energy.
// Grouped inset mac grammar: hero card, floating grouped cards,
// 13px Inter, hairline separators, blue-ON toggles, pickers,
// subpages with interruptible slide. Real backend rows call only
// existing Backend invokables; everything else persists via
// Backend.prefGet/prefSet and is labelled backend-pending in its
// detail — no row fakes an effect. DHCP renew, service down/
// delete, manual DNS, profile zone, add-service, join-other
// options, Bluetooth wake, stealth and dim-on-battery are real
// (nmcli/sysfs/sysctl/powerdevilrc, re-read confirmed). VPN
// create/import, 802.1X, polkit administrator checks, hotspot
// clients (ip neigh), Samba/Rygel sharing and firewall block-all
// are real too, each settled on a re-read. So are: known-Wi-Fi
// password copy (nmcli -s to clipboard), Samba shared-folder list
// (testparm), hotspot idle-off timer, VPN kill switch (nftables
// output table), rotational-disk runtime sleep, RTC wake alarm +
// daily power schedule, and per-app firewall ports (ss listeners
// crossed with firewalld zone ports). Firewall
// (pkexec toggle),
// proxies (kioslaverc + environment.d) and Help (glass-help) are
// real; Wi-Fi notify and VPN menu-bar status write the shared
// shell store and the shell enforces them live (known-network
// notification, VPN pill). Limit IP address tracking is a real
// /etc/hosts tracker-domain block (no IP-hiding relay — the row
// says so) and Automatically allow signed software is a system
// timer opening firewalld ports for pacman-owned listeners.
// Also real: ask-to-join watcher timer (notify/ask for unknown
// networks while unjoined), VPN disconnect-on-session-lock
// watcher, screen sharing (gnome-remote-desktop / wayvnc),
// remote management (Cockpit socket) and optimised charging
// (80% charge cap + udev persistence), each re-read confirmed
// or honestly erroring when the server/battery support is absent.
// Also real: ask-to-join-hotspots watcher (SSID name match),
// VPN-over-metered guard timer, Bluetooth internet sharing
// (NetworkManager NAP profile), audio auto-switch
// (module-switch-on-connect), optimise-video-on-battery watcher
// (power-saver profile on battery, restored on AC) and the two
// firmware power rows (firmware-attributes Wake-on-AC /
// flip-to-boot, honest refusal when firmware exposes neither).
// Also real: hotspot Share-from (saved-profile route metrics,
// re-read derived, mixed order reads Unknown), Discoverable-as
// (computer name) and Energy usage by app (top CPU time from
// /proc, labelled CPU time not watts).
// Also real: logind lid/power-key policy and CPU governor
// (pkexec drop-in/sysfs, re-read), Bluetooth device rename and
// adapter alias (BlueZ Alias via busctl, re-read) and computer
// name (hostnamectl). Bluetooth ear/noise/mic
// rows are PipeWire processing on this computer (echo-cancel
// noise cancelling, remap-source mic channel, pause-on-
// disconnect watcher); the headset's own ANC, transparency
// and wear detection stay firmware and the rows say so.
// Batch 3: DHCP hostname (v4+v6), ignore-automatic-routes
// (v4+v6), IPv6 address generation, DHCP timeout, 802.1X auth
// retries and Wi-Fi scan MAC randomisation (nmcli profile
// fields), plus CUPS debug logging and cancel-any-job
// (cupsctl), each re-read confirmed.
// Also real: ignore-automatic-DNS, IPv6 privacy, auto-connect
// priority and reconnect retries (nmcli profile fields), Wi-Fi
// preferred band and power saving (joined Wi-Fi profile),
// multicast DNS and LLMNR (resolvectl per interface) and CUPS
// remote administration (cupsctl), each re-read confirmed.
// Pairing confirmation
// reads the live pairing-agent process + BlueZ Pairable state,
// and Per-app VPN reads live tunnel state from NetworkManager
// (per-app selection itself needs a cgroup backend; the row
// says so instead of faking a picker).
// Batch 2: auto-join/forget for the joined network and forget
// for the Bluetooth device are live actions (no longer pointers
// to another page); interface status + link speed (nmcli state,
// sysfs rate), joined-network security + hidden flag, local-only
// routing (never-default), hotspot client isolation
// (ap-isolation), CUPS remote-any, editable search domains
// (ipv4.dns-search), Bluetooth pairable + adapter address
// (bluetoothctl show) and lid-close on external power (logind
// HandleLidSwitchExternalPower) are real, re-read confirmed.
Flickable {
    id: root
    property string pane: "Wi-Fi"
    property string sub: ""
    property int prefRev: 0
    property double _lastRefreshMs: 0 // bumped on prefSet so row values re-read
    // "Make inactive services visible" is a real Settings filter:
    // off hides every interface whose operstate is not "up".
    readonly property bool showInactiveServices: {
        var rev = root.prefRev
        var v = Backend.prefGet("glass-settings-team1",
                                "network-make-inactive-services-visible",
                                true)
        return v === true || v === "true" || v === 1 }
    readonly property var visibleInterfaces:
        Backend.networkInterfaces.filter(
            i => root.showInactiveServices || i.state === "up")
    property string subTitle: ""
    property var stack: []
    contentHeight: col.implicitHeight + 48; clip: true

    // Tabbing rows walked focus below the Flickable fold, clipped
    // and invisible; reveal the focused control (Clock grammar).
    Connections { target: root.Window.window
        function onActiveFocusItemChanged() {
            var item = root.Window.window
                       ? root.Window.window.activeFocusItem : null
            if (!item || !root.visible) return
            for (var n = item; n; n = n.parent)
                if (n === col) {
                    var y = item.mapToItem(col, 0, 0).y
                    if (y < root.contentY)
                        root.contentY = Math.max(0, y - 8)
                    else if (y + item.height
                             > root.contentY + root.height)
                        root.contentY = y + item.height
                                        - root.height + 8
                    return
                }
        } }
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 6000; maximumFlickVelocity: 1400
    // Native scroll (Pratik, told 3x -- Dec 22): interactive
    // Flickable like Files, wheel + drag + flick from Qt itself.
    // The old interactive:false + custom WheelHandler killed drag
    // scroll by design and its delta maths clamped dead on
    // Wayland/VMware. pressDelay lets a drag steal from rows
    // before they press; a plain tap still clicks the row.
    flickableDirection: Flickable.VerticalFlick
    pressDelay: 50

readonly property var pages: {"Wi-Fi":[["",[["Known Networks","Networks this computer has joined before","nav","","","wifi-known"],["Join Other Network…","Join a hidden or unlisted network by name","nav","","","join-other"],["Hotspot","Share this connection with nearby devices","nav","","","hotspot"]]],["Joining",[["Ask to join networks","","realPicker","askJoin","",""],["Ask to join hotspots","","realPicker","askHotspots","",""],["Auto-join known networks","","realToggle","wifiAutoJoin","",""],["Notify when a known network is available","","toggle","wi-fi-notify-when-a-known-network-is-available",false,""]]],["Privacy",[["Private Wi-Fi address","Applies on next reconnect","realPicker","privateAddr","",""],["Block tracker and ad domains","Does not hide your IP address","realToggle","trackerBlock","",""],["Metered connection","Tell apps this connection is metered so they pause large downloads","realToggle","metered","",""]]]],"Bluetooth":[["",[["Discoverable","Nearby devices can find this computer while this is on","realToggle","btdisc","",""],["Discoverable as","Bluetooth adapter name other devices see while discoverable (BlueZ alias) · edit and press Return","realText","btAlias","",""]]]],"Network":[["Services",[["Interfaces","Live interfaces are listed below — click one for details","info","","",""],["Add Service…","Add a Wi-Fi, Ethernet, bridge or VPN service","nav","","","net-add"],["Service order","Which connection NetworkManager prefers when several are up · sets autoconnect priority on saved Ethernet and Wi-Fi profiles","realPicker","serviceOrder","",""],["Make inactive services visible","Show interfaces that are not up in the Interfaces list above","toggle","network-make-inactive-services-visible",true,""]]],["Security & Sharing",[["Firewall","Detected firewall tool and whether it is on","realInfo","firewall","",""],["Firewall Options…","Block all, stealth mode and per-app rules","nav","","","sheet:firewall"],["VPN…","Private network configurations","nav","","","vpn-main"],["Sharing…","File, screen, media and printer sharing","nav","","","sharing"]]],["Addressing",[["DNS Servers & Search Domains…","","nav","","","dns"],["Proxies…","Auto-discovery, configuration URL and manual proxies","nav","","","proxy"],["Airplane mode","Turn all radios off, including Bluetooth · turning it off re-enables Wi-Fi and mobile broadband (Bluetooth stays off)","realToggle","airplane","",""]]]],"VPN":[["Configurations",[["Add VPN Configuration…","WireGuard / OpenVPN / IKEv2, or import a file","nav","","","vpn-add"],["Show VPN status in menu bar","VPN pill in the menu bar while a VPN is connected · applied live by the shell","toggle","vpn-show-vpn-status-in-menu-bar",false,""],["Disconnect when switching users","A watcher downs every active VPN when this session locks, which user switching does · it does not reconnect on unlock","realToggle","vpnDiscSwitch","",""]]],["Safety",[["Block traffic if VPN drops (kill switch)","Drops non-tunnel traffic except loopback, DHCP and VPN server endpoints (nftables) · server addresses are baked in, cycle the toggle if the server moves · administrator approval may be asked","realToggle","vpnKillSwitch","",""],["Allow VPN over metered connections","Off: a watcher checks every minute and disconnects the VPN while the underlying connection is metered · it does not reconnect","realToggle","vpnMetered","",""],["Connect on demand","Auto-connect saved VPN configurations","realToggle","vpnAutoJoin","",""],["Per-app VPN…","Choose apps that use the tunnel","nav","","","vpn-apps"]]]],"Energy":[["Power",[["Battery","Live power state","realInfo","energy","",""],["CPU governor","cpufreq scaling governor on every CPU · administrator approval may be asked · a power profile may override it","realPicker","governor","",""],["Uptime","Time since this computer started","realInfo","uptime","",""]]],["Energy Saver",[["Power profile","Performance and battery trade-off, confirmed by power-profiles-daemon","realPicker","powerProfile","",""],["Slightly dim the display on battery","PowerDevil dims after 2 minutes idle on battery (powerdevilrc)","realToggle","dimOnBattery","",""],["Wake for network access","Wake this computer over Ethernet with a magic packet","realPicker","wakeOnLan","",""],["Optimise video streaming while on battery","On battery a watcher switches the power profile to Power Saver (lower CPU/GPU clocks for video) and restores your previous profile on AC · it does not change streaming quality in apps","realToggle","videoBattery","",""],["Prevent automatic sleeping","Holds a systemd sleep inhibitor while on · also applies on battery","realToggle","preventSleep","",""],["Idle action","What logind does after idle time · changing it needs an administrator","realInfo","sleepIdle","",""],["When the lid closes","logind HandleLidSwitch · administrator approval may be asked · applies immediately","realPicker","sleepLid",["Sleep","Hibernate","Lock","Do nothing","Shut down"],""],["When the lid closes on external power","logind HandleLidSwitchExternalPower · administrator approval may be asked · applies immediately","realPicker","sleepLidExternal",["Sleep","Hibernate","Lock","Do nothing","Shut down"],""],["Power key","logind HandlePowerKey · administrator approval may be asked · applies immediately","realPicker","sleepPowerKey",["Sleep","Hibernate","Lock","Do nothing","Shut down"],""],["Put hard disks to sleep when possible","Rotational disks use runtime power management and spin down when idle · administrator approval may be asked","realToggle","diskSleep","",""]]],["Battery Health & Schedule",[["Battery Health…","Maximum capacity, cycle count and charging","nav","","","battery-health"],["Schedule…","Start up or wake, and sleep, restart or shut down","nav","","","energy-schedule"],["Restart automatically after a power failure","Firmware setting (Wake on AC / AC recovery), read and written through firmware attributes · administrator approval may be asked · firmware that does not expose it says so instead of faking it","realToggle","fwAc","",""],["Start up automatically after the lid is opened","Firmware setting (flip-to-boot style), read and written through firmware attributes · administrator approval may be asked · firmware that does not expose it says so instead of faking it","realToggle","fwLid","",""]]],["Usage",[["Energy usage by app","Top programs by CPU time since boot (from /proc) · CPU time, not watts — no per-app power meter exists","realInfo","energyByApp","",""],["Battery level history","Charge readings recorded by UPower on this computer","realInfo","batteryHistory","",""]]]]}
readonly property var subpages: {"wifi-known": [["More", [["Preferred order", "Which known network wins when several are in range", "picker", "wifi-known-preferred-order", ["Strongest signal", "Most recent", "Manual order"], ""], ["Copy password", "Use Copy password beside a saved network below — you may be asked for your password first", "info", "", "", ""]]]], "join-other": [["Join Other Network", [["Network name and password", "Use the fields below to join", "info", "", "", ""], ["Security", "Security type used when you join below · Enterprise needs the 802.1X page", "picker", "join-other-security", ["WPA2/WPA3 Personal", "WPA2 Enterprise", "WEP", "None"], ""], ["Remember this network", "This computer will join it automatically when it is in range", "toggle", "join-other-remember-this-network", true, ""], ["Hidden network", "This network does not broadcast its name", "toggle", "join-other-hidden-network", false, ""]]]], "hotspot": [["Hotspot", [["Allow others to join", "Share this computer's connection over Wi-Fi · starting it disconnects the current Wi-Fi network", "realToggle", "hotspot", "", ""], ["Network name", "Shown to nearby devices once sharing is on", "realInfo", "hotspotSsid", "", ""], ["Password", "Generated on first run and read back from the hotspot profile", "realInfo", "hotspotPassword", "", ""], ["Band", "Radio band for the hotspot · applies next time it starts", "realPicker", "hotspotBand", "", ""], ["Share from", "Which connection the hotspot shares · sharing from Wi-Fi needs a second adapter while the hotspot runs", "realPicker", "hotspotShareFrom", ["Ethernet", "Wi-Fi"], ""], ["Connected devices", "Devices connected to the hotspot · one that just left may linger briefly", "realInfo", "hotspotClients", "", ""], ["Power saving", "Turns the hotspot off when no device is connected", "realToggle", "hotspotPowerSaving", "", ""], ["Client isolation", "Connected devices cannot see each other, only this computer · applies next time it starts", "realToggle", "hotspotIsolation", "", ""]]]], "wifi-advanced": [["Advanced", [["Known-network order", "Same setting as Known Networks › Preferred order", "picker", "wifi-advanced-known-network-order", ["Strongest signal", "Most recent", "Manual order"], ""], ["Remove a known network", "Forget a saved network in Wi-Fi › Known Networks", "info", "", "", ""]]], ["Require an administrator password to", [["Create computer-to-computer networks", "Sharing a hotspot asks for administrator approval", "realCheck", "wifiAdminCreate", "", ""], ["Change networks", "Joining or leaving a network asks for administrator approval", "realCheck", "wifiAdminChange", "", ""], ["Turn Wi-Fi on or off", "Switching Wi-Fi on or off asks for administrator approval", "realCheck", "wifiAdminToggle", "", ""]]], ["Hardware", [["Wi-Fi MAC address", "Hardware address of the Wi-Fi adapter", "realInfo", "netMac", "", ""], ["TCP/IP, DNS & Proxies…", "Addressing, name servers and proxy settings", "nav", "", "", "net-details"]]]], "wifi-details": [["This Network", [["Auto-join this network", "Join automatically when in range", "realToggle", "dot1xAuto", "", ""], ["Private Wi-Fi address", "Hardware address for the joined network · applies on next reconnect", "realPicker", "privateAddr", "", ""], ["Limit IP address tracking", "Same setting as Wi-Fi › Limit IP address tracking · does not hide your IP address", "realToggle", "trackerBlock", "", ""], ["Metered connection", "Tell apps this connection is metered so they pause large downloads", "realToggle", "metered", "", ""], ["Preferred band", "Radio band for this network · applies on next reconnect", "realPicker", "wifiBand", "", ""], ["Wi-Fi power saving", "Power saving for this network · applies on next reconnect", "realPicker", "wifiPowersave", "", ""], ["Security", "Security type of the joined network", "realInfo", "wifiSecurity", "", ""], ["Hidden network", "This network does not broadcast its name · applies on next reconnect", "realToggle", "wifiHidden", "", ""], ["Random address while scanning", "Use a random hardware address while looking for networks, so scans cannot be tied to this computer", "realToggle", "wifiScanRandMac", "", ""], ["Forget this network", "Removes this network and its saved password from this computer", "action", "", "", "forget-joined"]]], ["TCP/IP", [["Configure IPv4", "How this computer gets its IPv4 address", "realPicker", "ipv4Method", "", ""], ["IP address", "Address on the active connection", "realInfo", "netIp", "", ""], ["Subnet mask", "From the active connection prefix", "realInfo", "netSubnet", "", ""], ["Router", "Default gateway", "realInfo", "netGateway", "", ""], ["Renew DHCP lease", "Ask the router for a fresh address · reconnects briefly", "action", "", "", "renew-dhcp"], ["Configure IPv6", "How this computer gets its IPv6 address", "realPicker", "ipv6Method", "", ""]]], ["DNS & Proxies", [["DNS Servers & Search Domains…", "", "nav", "", "", "dns"], ["Proxies…", "Auto-discovery, configuration URL and manual proxies", "nav", "", "", "proxy"], ["802.1X…", "Enterprise authentication for this network", "nav", "", "", "dot1x"], ["MTU", "Maximum packet size on the active connection", "realPicker", "mtu", "", ""]]]], "bt-advanced": [["Advanced", [["Allow Bluetooth devices to wake this computer", "Adapter wake-from-suspend switch (sysfs power/wakeup) · administrator approval may be asked", "realToggle", "btWake", "", ""], ["Share internet connection with Bluetooth devices", "Paired devices can use this connection (NetworkManager Bluetooth NAP hotspot) · client addressing needs dnsmasq", "realToggle", "btShare", "", ""], ["Discoverable timeout", "How long this computer stays visible, confirmed by BlueZ", "realPicker", "btTimeout", "", ""], ["Allow new pairings", "New devices may pair with this computer · confirmed by BlueZ", "realToggle", "btPairable", "", ""], ["Show Bluetooth in menu bar", "Menu bar Bluetooth icon, applied live by the shell", "toggle", "bt-advanced-show-bluetooth-in-menu-bar", true, ""], ["Pairing confirmation", "Pairing agent running in this session and adapter pairable state, read from BlueZ and the process list", "realInfo", "btPairing", "", ""]]]], "bt-device": [["Device", [["Name", "Shown on this computer only (BlueZ alias) · edit and press Return", "realText", "btDevName", "", ""], ["Address", "Bluetooth hardware address", "realInfo", "btDevAddress", "", ""], ["Battery", "Shown when the device reports it — absent is never shown as 0%", "realInfo", "btDevBattery", "", ""], ["Paired", "Bonded with this computer", "realInfo", "btDevPaired", "", ""], ["Connected", "Live connection state", "realInfo", "btDevConnected", "", ""], ["Trusted", "Trusted devices may reconnect without asking — use Trust in the device list section below", "realInfo", "btDevTrusted", "", ""], ["Connect automatically", "Trusted devices may reconnect without asking · confirmed by BlueZ", "realToggle", "btAuto", "", ""], ["Forget this device", "Unpairs this device from this computer", "action", "", "", "forget-bt-device"]]], ["Audio & Input", [["Audio profile", "Quality for music, or microphone for calls · confirmed by PipeWire", "realPicker", "btAudioProfile", "", ""], ["Automatic switching", "Newly connected audio devices become the output (module-switch-on-connect) · applies to all audio devices, not just this one", "realToggle", "btAutoSwitch", "", ""], ["Pause media on disconnect", "Pauses playing media when the last Bluetooth audio device disconnects (watcher + MPRIS) · wear detection inside the earbuds is firmware and stays unavailable", "realToggle", "btPause", "", ""], ["Microphone", "Left or right channel of the current default microphone, as the default input (PipeWire remap-source) · a mono microphone has no side to choose and errors · which earbud mic is used stays firmware", "realPicker", "btMicChannel", ["Automatic", "Left", "Right"], ""], ["Noise control", "Microphone noise cancelling on this computer (PipeWire echo-cancel source as the default input) · the headset's own ANC and transparency are firmware and stay unavailable", "realPicker", "btNoise", ["Off", "Noise cancelling"], ""]]]], "net-iface": [["Interface", [["Status", "Active connection state, from NetworkManager", "realInfo", "netStatus", "", ""], ["Link speed", "Negotiated link rate reported by the adapter · many Wi-Fi drivers do not report it", "realInfo", "linkSpeed", "", ""], ["IP address", "Address on the active connection", "realInfo", "netIp", "", ""], ["Router", "Default gateway", "realInfo", "netGateway", "", ""], ["Hardware (MAC) address", "Hardware address of the Wi-Fi adapter", "realInfo", "netMac", "", ""], ["Configure IPv4", "How this computer gets its IPv4 address", "realPicker", "ipv4Method", "", ""], ["Configure IPv6", "How this computer gets its IPv6 address", "realPicker", "ipv6Method", "", ""], ["Network profile", "Public hides sharing and discovery · sets the profile firewall zone (home/public), enforced by firewalld when it runs", "realPicker", "netProfile", "", ""], ["Metered connection", "Tell apps this connection is metered so they pause large downloads", "realToggle", "metered", "", ""], ["Use only for local resources", "Internet traffic takes another connection; this one serves only its own network (never-default route) · confirmed by NetworkManager · applies on next reconnect", "realToggle", "neverDefault", "", ""], ["MTU", "Maximum packet size on the active connection", "realPicker", "mtu", "", ""], ["IPv6 privacy", "Temporary IPv6 addresses for outgoing connections on this profile · confirmed by NetworkManager · applies on next reconnect", "realPicker", "ipv6Privacy", "", ""], ["Auto-connect priority", "Which saved connection wins when several can auto-connect · confirmed by NetworkManager", "realPicker", "autoPriority", "", ""], ["Reconnect retries", "How many times NetworkManager retries auto-connecting this profile after a failure · confirmed by NetworkManager", "realPicker", "reconnectRetries", "", ""], ["Send hostname with DHCP", "Tell the DHCP server this computer's name so it can register it in DNS · on the active connection profile, confirmed by NetworkManager · applies on next reconnect", "realToggle", "dhcpHostname", "", ""], ["Send hostname with DHCPv6", "Tell the DHCPv6 server this computer's name · on the active connection profile, confirmed by NetworkManager · applies on next reconnect", "realToggle", "dhcp6Hostname", "", ""], ["Ignore automatic IPv4 routes", "Do not install routes the network offers over DHCP · on the active connection profile, confirmed by NetworkManager · applies on next reconnect", "realToggle", "ignoreAutoRoutes", "", ""], ["Ignore automatic IPv6 routes", "Do not install routes from router advertisements or DHCPv6 · on the active connection profile, confirmed by NetworkManager · applies on next reconnect", "realToggle", "ignoreAutoRoutes6", "", ""], ["IPv6 address generation", "How the host part of SLAAC addresses is made · Stable privacy hides the hardware address, EUI-64 derives it from it · confirmed by NetworkManager · applies on next reconnect", "realPicker", "ipv6AddrGen", "", ""], ["DHCP timeout", "How long NetworkManager waits for a DHCP answer before giving up · confirmed by NetworkManager", "realPicker", "dhcpTimeout", "", ""]]], ["More", [["DNS Servers & Search Domains…", "", "nav", "", "", "dns"], ["Proxies…", "", "nav", "", "", "proxy"], ["802.1X…", "Enterprise authentication", "nav", "", "", "dot1x"], ["Make service inactive", "Stops using this service without deleting it · disconnects now", "action", "", "", "service-inactive"], ["Delete service…", "Removes the saved profile from NetworkManager", "action", "", "", "service-delete"]]]], "net-add": [["Add Service", [["Interface", "Service type Create adds as a saved NetworkManager profile", "picker", "net-add-interface", ["Wi-Fi", "Ethernet", "Bridge", "VPN", "Bond", "VLAN"], ""], ["Create", "Adds the profile above through NetworkManager · VPN needs the VPN page", "action", "", "", "add-service"]]]], "dns": [["DNS", [["DNS servers", "Servers in use on the active connection, from NetworkManager", "realInfo", "netDns", "", ""], ["Manual DNS servers", "Comma-separated addresses — edit below; empty returns to automatic", "info", "", "", ""], ["Search domains", "Domains appended to short hostnames, from NetworkManager · manual ones are edited below", "realInfo", "netDomain", "", ""], ["Encrypted DNS", "DNS over TLS on the active connection profile · confirmed by NetworkManager", "realPicker", "dnsOverTls", "", ""], ["DNSSEC validation", "Validate DNS answers on this interface · confirmed by systemd-resolved", "realToggle", "dnssec", "", ""], ["Ignore automatic DNS", "Use only the manual DNS servers above, not the ones the network offers · confirmed by NetworkManager · setting manual servers turns this on", "realToggle", "ignoreAutoDns", "", ""], ["Multicast DNS", "Find devices by .local name on this interface · confirmed by systemd-resolved", "realToggle", "mdns", "", ""], ["LLMNR", "Link-local name resolution on this interface · confirmed by systemd-resolved", "realToggle", "llmnr", "", ""]]]], "proxy": [["Proxies", [["Proxy mode", "KDE apps apply this now · other apps at next sign-in · confirmed from kioslaverc", "realPicker", "proxyMode", "", ""], ["Web proxy (HTTP)", "Server in use, from kioslaverc — edit below", "realInfo", "proxyHttp", "", ""], ["Secure web proxy (HTTPS)", "Server in use, from kioslaverc — edit below", "realInfo", "proxyHttps", "", ""], ["SOCKS proxy", "Server in use, from kioslaverc — edit below", "realInfo", "proxySocks", "", ""], ["Configuration URL", "PAC file address for Automatic mode — edit below", "realInfo", "proxyPac", "", ""], ["Bypass proxy for these hosts & domains", "Comma-separated — edit below", "realInfo", "proxyNoProxy", "", ""]]]], "dot1x": [["802.1X", [["Authentication", "On the joined Wi-Fi profile · sets key management to WPA-EAP · confirmed by NetworkManager · reconnect to apply", "realPicker", "dot1xAuth", "", ""], ["Username & CA certificate", "Use the fields below — written to the joined profile (802-1x.identity / ca-cert)", "info", "", "", ""], ["Connect automatically", "Auto-join this network · confirmed by NetworkManager", "realToggle", "dot1xAuto", "", ""], ["Authentication retries", "How many times NetworkManager retries 802.1X authentication before giving up · on the active connection profile, confirmed by NetworkManager", "realPicker", "authRetries", "", ""]]]], "firewall": [["Firewall", [["Firewall", "Turn the detected firewall on or off · administrator approval may be asked", "realToggle", "firewall", "", ""], ["Status", "Detected tool and state, re-read after every change", "realInfo", "firewall", "", ""], ["Block all incoming connections", "Drops incoming connections that no rule explicitly allows · firewalld zone target or ufw default policy · administrator approval may be asked", "realToggle", "blockAll", "", ""], ["Stealth mode", "Do not respond to ping probes, IPv4 or IPv6 (echo-ignore sysctls, persisted) · administrator approval may be asked", "realToggle", "stealth", "", ""], ["Automatically allow signed software", "A watcher checks every 2 minutes and opens firewalld ports for listening software installed from system packages (pacman ownership is the signature here) · ports it opened close again when the app stops · administrator approval may be asked", "realToggle", "signedAutoAllow", "", ""], ["Per-app Rules…", "Allow or block incoming connections per app", "nav", "", "", "fw-apps"]]]], "fw-apps": [["Per-app Rules", [["Listening apps", "Listed below — Allow opens that app's port in the firewalld default zone, Block closes it", "info", "", "", ""]]]], "net-details": [["TCP/IP", [["Configure IPv4", "How this computer gets its IPv4 address", "realPicker", "ipv4Method", "", ""], ["IP address", "Address on the active connection", "realInfo", "netIp", "", ""], ["Subnet mask", "From the active connection prefix", "realInfo", "netSubnet", "", ""], ["Router", "Default gateway", "realInfo", "netGateway", "", ""], ["Renew DHCP lease", "Ask the router for a fresh address · reconnects briefly", "action", "", "", "renew-dhcp"], ["Configure IPv6", "How this computer gets its IPv6 address", "realPicker", "ipv6Method", "", ""]]], ["More", [["DNS Servers & Search Domains…", "", "nav", "", "", "dns"], ["Proxies…", "", "nav", "", "", "proxy"], ["802.1X…", "", "nav", "", "", "dot1x"]]]], "vpn-main": [["VPN", [["Add VPN Configuration…", "", "nav", "", "", "vpn-add"], ["Add a configuration", "Import a WireGuard or OpenVPN profile with nmcli connection import, then it appears above", "info", "", "", ""]]]], "vpn-add": [["Add VPN", [["Type", "Used by Create and Import below · WireGuard is imported from a .conf file (it needs keys)", "picker", "vpn-add-type", ["WireGuard", "OpenVPN", "IKEv2", "L2TP/IPsec (legacy)"], ""], ["Authentication", "Used by Create below · certificate and shared-secret profiles may still need key files from an imported configuration", "picker", "vpn-add-authentication", ["Password", "Certificate", "Shared secret"], ""], ["Display name, server & account", "Use the fields below — creating and importing are real, through NetworkManager · OpenVPN/IKEv2/L2TP need their NetworkManager plugin", "info", "", "", ""]]], ["Options", [["Send all traffic over VPN", "Existing VPN configurations route all traffic through the tunnel · confirmed by NetworkManager", "realToggle", "vpnAllTraffic", "", ""], ["Disconnect when switching users", "A watcher downs every active VPN when this session locks, which user switching does · it does not reconnect on unlock", "realToggle", "vpnDiscSwitch", "", ""], ["Show in menu bar", "Same setting as VPN › Show VPN status in menu bar · applied live by the shell", "toggle", "vpn-add-show-in-menu-bar", false, ""]]]], "vpn-apps": [["Per-app VPN", [["Per-app selection", "Per-app routing needs a cgroup tunnel backend that does not ship yet · tunnel state is live from NetworkManager", "realInfo", "vpnApps", "", ""]]]], "battery-health": [["Battery Health", [["Maximum capacity", "Measured against the battery's design capacity", "realInfo", "batteryHealth", "", ""], ["Cycle count", "Charge cycles reported by the battery", "realInfo", "batteryCycles", "", ""], ["Condition", "Battery state reported by the system", "realInfo", "batteryCondition", "", ""], ["Optimised battery charging", "Caps charging at 80% to slow battery wear, kept across restarts by a udev rule · no routine learning; needs a battery that exposes a charge limit", "realToggle", "optimisedCharging", "", ""], ["Charge limit", "Stop charging at this level · writing it may need administrator access", "realSlider", "chargeLimit", "", ""]]]], "energy-schedule": [["Schedule", [["Start up or wake", "Sets the RTC wake alarm for the next matching day and time — one-shot, re-arm after it fires · administrator approval may be asked", "realToggle", "wakeSchedule", "", ""], ["Wake on", "Days the wake alarm is set for", "realPicker", "wakeDays", ["Weekdays", "Every day", "Weekends"], ""], ["Wake time", "Time this computer wakes", "realPicker", "wakeTime", ["06:00", "07:00", "08:00", "09:00", "12:00", "18:00", "20:00", "22:00"], ""], ["Then", "Daily power action (systemd user timer) · logind may refuse at fire time if other sessions are active", "realPicker", "powerAction", ["Off", "Sleep", "Restart", "Shut Down"], ""], ["Time", "Time the power action runs", "realPicker", "powerTime", ["22:00", "23:00", "00:00", "01:00", "06:00", "07:00", "08:00"], ""]]]], "sharing": [["Sharing", [["Computer name", "System hostname · administrator approval may be asked · edit and press Return", "realText", "hostname", "", ""], ["File sharing", "Samba file sharing (smb + nmb services) · shared folders come from Samba configuration · administrator approval may be asked", "realToggle", "fileSharing", "", ""], ["Media sharing", "Share media to DLNA devices on the local network (Rygel user service)", "realToggle", "mediaSharing", "", ""], ["Screen sharing", "Runs gnome-remote-desktop, or wayvnc when that is installed instead · turning it on names the install fix when neither exists", "realToggle", "screenSharing", "", ""], ["Screen sharing password", "User vision · generated on first run and kept in an owner-only config; wayvnc never runs without it", "realInfo", "screenSharingPassword", "", ""], ["Remote login (SSH)", "Allow SSH login · starts/stops sshd, administrator approval may be asked", "realToggle", "ssh", "", ""], ["Remote management", "Cockpit web console (cockpit.socket + cockpit.service) for administering this computer from a browser · turning it off stops the service too · turning it on names the install fix when Cockpit is absent", "realToggle", "remoteMgmt", "", ""], ["Printer sharing", "Share printers through CUPS · administrator approval may be asked", "realToggle", "printerSharing", "", ""], ["Allow remote administration", "Other machines can open the CUPS web interface as administrator · administrator approval may be asked", "realToggle", "cupsRemoteAdmin", "", ""], ["Allow printing from the internet", "Machines outside the local network may print through CUPS · administrator approval may be asked", "realToggle", "cupsRemoteAny", "", ""], ["Printer debug logging", "CUPS writes detailed debug logs · generates a lot of log data, turn it off after troubleshooting · administrator approval may be asked", "realToggle", "cupsDebugLogging", "", ""], ["Cancel other users' print jobs", "Any user may cancel print jobs owned by others through CUPS · administrator approval may be asked", "realToggle", "cupsUserCancelAny", "", ""], ["Internet sharing", "Share this connection over a Wi-Fi hotspot · confirmed by NetworkManager · starting it disconnects the current Wi-Fi network", "realToggle", "hotspot", "", ""], ["Bluetooth sharing", "Receive files over Bluetooth · enables/disables the OBEX user service", "realToggle", "bluetoothSharing", "", ""], ["Shared folders", "Samba shares reported by testparm and usershares", "realInfo", "sharedFolders", "", ""]]]]}
    readonly property var sections: root.sub.length > 0
        ? (root.subpages[root.sub] || []) : (root.pages[root.pane] || [])
    property real slide: 0
    property real fade: 1
    Behavior on slide { NumberAnimation { duration: Theme.springMs
                                           easing.type: Easing.OutCubic } }
    Behavior on fade { NumberAnimation { duration: Theme.fadeMs
                                          easing.type: Easing.OutCubic } }
    // Sheets are opened by the owning pane file (only where macOS
    // grammar calls for one); goSub routes "sheet:<id>" targets here.
    signal sheetRequested(string id, string title)
    property string sheetSub: ""
    property string sheetTitle: ""
    function openSheetSub(name, title) {
        root.sheetSub = name; root.sheetTitle = title
        if (name === "wifi-advanced") Backend.refreshKnownWifi()
        genericSheet.open()
    }
    onSheetRequested: (id, title) => {
        if (root.subpages[id]) root.openSheetSub(id, title) }
    property string joinSsid: ""
    property bool joinSecured: true
    property string forgetName: ""
    property string forgetAddress: ""
    property string forgetWifiName: ""
    property string forgetWifiUuid: ""
    property string btDeviceAddress: ""
    property string btDeviceName: ""
    // Batch1027 F2: net-iface rows/actions read the PRIMARY
    // connection (networkInfo.device); remember which interface
    // was tapped so a secondary page can never act on it silently.
    property string selectedIface: ""
    readonly property bool ifaceIsPrimary:
        root.selectedIface.length > 0
        && root.selectedIface
           === root.mapVal(Backend.networkInfo, "device")
    function goSub(title, target) {
        if (target === "help") { Backend.openHelp(); return }
        if (target === "renew-dhcp") { Backend.renewDhcpLease(); return }
        if (target === "service-inactive") {
            if (root.sub === "net-iface" && !root.ifaceIsPrimary) return
            Backend.deactivatePrimaryService(); return }
        if (target === "service-delete") {
            if (root.sub === "net-iface" && !root.ifaceIsPrimary) return
            serviceDeleteDialog.open(); return }
        if (target === "forget-joined") {
            root.forgetWifiName =
                root.mapVal(Backend.networkInfo, "connection")
                || qsTr("this network")
            root.forgetWifiUuid =
                root.mapVal(Backend.networkInfo, "wifiUuid") || ""
            wifiForgetDialog.open(); return }
        if (target === "forget-bt-device") {
            root.forgetName = root.btDeviceName
            root.forgetAddress = root.btDeviceAddress
            forgetDialog.open(); return }
        if (target === "add-service") {
            Backend.addNetworkService(Backend.prefGet(
                "glass-settings-team1", "net-add-interface",
                "Wi-Fi")); return }
        if (target.indexOf("sheet:") === 0) {
            root.sheetRequested(target.slice(6), title); return }
        root.stack = root.stack.concat([{ sub: root.sub, title: root.subTitle }])
        root.slide = 22; root.fade = 0.25
        root.subTitle = title; root.sub = target
        root.contentY = 0; root.slide = 0; root.fade = 1
        root.refreshReal()
    }
    function resetSub() {
        root.stack = []; root.sub = ""; root.subTitle = ""
        root.contentY = 0; root.refreshReal() }
    function goBack() {
        // Empty stack with a sub open = deep link / openSub entry
        // (Software Update): pop to the pane root, never strand.
        if (root.stack.length === 0) {
            if (root.sub.length > 0) root.resetSub()
            return }
        var prev = root.stack[root.stack.length - 1]
        root.stack = root.stack.slice(0, -1)
        root.slide = -22; root.fade = 0.25
        root.sub = prev.sub; root.subTitle = prev.title
        root.contentY = 0; root.slide = 0; root.fade = 1
        root.refreshReal()
    }
    onPaneChanged: { root.sub = ""; root.subTitle = ""; root.stack = []
                     root.contentY = 0; root.slide = 14; root.slide = 0
                     root.refreshReal() }
    onVisibleChanged: if (visible) root.refreshReal()
    Component.onCompleted: {
        if (Backend.initialSub.length > 0
                && root.subpages[Backend.initialSub]) {
            root.sub = Backend.initialSub
            root.subTitle = Backend.initialSubTitle.length > 0
                ? Backend.initialSubTitle : Backend.initialSub }
        root.refreshReal() }
    // QA sheet proof: only opens over a real listed network/device.
    Timer { interval: 600; running: Backend.initialSheet.length > 0
        onTriggered: {
            if (Backend.initialSheet === "wifi-join"
                    && Backend.wifiNetworks.length > 0) {
                root.joinSsid = Backend.wifiNetworks[0].ssid
                root.joinSecured = Backend.wifiNetworks[0].secured
                joinSheet.open() }
            else if (root.subpages[Backend.initialSheet])
                root.openSheetSub(Backend.initialSheet,
                                  Backend.initialSheet)
            else if (Backend.initialSheet === "bt-forget"
                    && Backend.bluetoothDevices.length > 0) {
                root.forgetName = Backend.bluetoothDevices[0].name
                root.forgetAddress = Backend.bluetoothDevices[0].address
                forgetDialog.open() } } }
    function inList(v, list) { return list.indexOf(v) >= 0 }
    function mapVal(map, key) { return map[key] }
    // First paint before probes: refreshReal spawns subprocess
    // chains that starve QML incubation/layout on slow CPUs and
    // the pane sat blank (Dec 23 VM: General blank >3 min TCG).
    // Defer until the column has real height, then refresh once;
    // values update live via changed() when probes land.
    property bool _firstPaintDone: false
    // Real first frame, not contentHeight: height flips during
    // incubation, before paint, and probes then competed with
    // first paint (Dec 23 audit). frameSwapped = painted.
    Connections { target: root.Window.window
        function onFrameSwapped() {
            if (!root._firstPaintDone && root.visible
                    && root.contentHeight > 200) {
                root._firstPaintDone = true
                root.refreshReal() } } }
    // Batch1027 F5: a refresh dropped by the 120 ms throttle is
    // retried once the window passes, for the then-current pane/sub.
    Timer { id: refreshTrailing; interval: 130; repeat: false
            onTriggered: root.refreshReal() }
    function refreshReal() {
        if (!root.visible) return
        if (!root._firstPaintDone && root.contentHeight <= 200)
            return
        if (!root._firstPaintDone) return
        // onPaneChanged + onVisibleChanged both fire on a
        // cross-group select; without this guard every select
        // spawned the backend refresh set twice (Dec 20 2026
        // select lag). One refresh per 120 ms is plenty: the
        // pane/sub it reads cannot legitimately change faster.
        var nowMs = Date.now()
        if (nowMs - root._lastRefreshMs < 120) {
            refreshTrailing.restart(); return }
        root._lastRefreshMs = nowMs
        if (root.sub === "wifi-known"
                || root.sub === "wifi-advanced")
            Backend.refreshKnownWifi()
        if (root.sub === "bt-device"
                && root.btDeviceAddress.length > 0)
            Backend.refreshBluetoothDevice(root.btDeviceAddress)
        if (root.pane === "Wi-Fi") Backend.refreshWifi(false)
        else if (root.pane === "Bluetooth") Backend.refreshBluetooth()
        else if (root.pane === "Energy") {
            Backend.refreshPower(); Backend.refreshWired() }
        else if (root.pane === "Sound") Backend.refreshSound()
        else if (root.pane === "Displays") Backend.refreshDisplay()
        // Addressing/VPN/hotspot/SSH rows live across these panes.
        if (root.inList(root.pane, ["Wi-Fi", "Network", "VPN", "Energy"])
                || root.inList(root.sub, ["wifi-details", "wifi-advanced", "net-iface", "net-details", "dns", "hotspot", "sharing", "vpn-main", "vpn-add", "vpn-apps", "dot1x", "battery-health"]))
            Backend.refreshNetwork()
        if (root.pane === "Network" || root.sub === "firewall") {
            Backend.refreshFirewall()
            Backend.refreshSecurityExtras() }
        if (root.sub === "fw-apps") Backend.refreshFirewallApps()
        if (root.sub === "proxy") Backend.refreshProxy()
        if (root.pane === "Wi-Fi" || root.pane === "VPN"
                || root.pane === "Energy"
                || root.sub === "hotspot"
                || root.sub === "sharing"
                || root.sub === "bt-advanced"
                || root.sub === "bt-device")
            Backend.refreshSharingExtras()
        if (root.pane === "Energy")
            Backend.refreshEnergySchedule()
    }

    // macOS Settings popup: plain label + circular double-chevron badge (video f-1145); click opens a real
    // popover menu (GlassContextMenu: checkmark on the current
    // value, hover, Up/Down/Home/End, type-select, Esc/click-away
    // dismiss). It never cycles values on click.
    component Picker: Rectangle {
        id: pk
        property var options: []
        property string value: ""
        // Row-label context for AT: the value alone ("On",
        // "100%") does not say which setting this is.
        property string label: ""
        // No options = nothing to pick: read as
        // disabled, not as a live capsule that
        // swallows clicks and Tab stops.
        readonly property bool _usable: pk.options.length > 0
        signal picked(string v)
        implicitWidth: Math.min(pkText.implicitWidth + 38, 264,
            pk.Window ? pk.Window.width * 0.45 : 264)
        implicitHeight: 28
        // Video Settings grammar (f-1145 Wi-Fi): plain label +
        // circular double-chevron badge, NO grey pill/border/
        // shadow at rest. Sheet popups (f-0484) are the grey
        // soft-rect GlassPopupButton shape, not this row control.
        radius: Theme.radiusField
        color: "transparent"
        border.width: 1
        border.color: pk.activeFocus ? Theme.focusRing : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Behavior on border.color {
            ColorAnimation { duration: Theme.fadeMs } }
        Text { textFormat: Text.PlainText; id: pkText
               anchors.left: parent.left; anchors.leftMargin: 4
               anchors.right: pkChev.left; anchors.rightMargin: 8
               anchors.verticalCenter: parent.verticalCenter
               text: pk.value; elide: Text.ElideRight
               color: pk._usable ? Theme.text : Theme.disabledText
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        Rectangle { id: pkChev
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22; height: 22; radius: 11
                    color: !(pk._usable) ? Theme.disabledCapsule
                         : pkArea.pressed ? Theme.selection
                         : pkArea.containsMouse || pk.activeFocus
                           ? Theme.capsuleHover : Theme.capsule
                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                                y: 3; name: "chevron-up"; width: 9; height: 9
                                color: pk._usable ? Theme.muted
                                                  : Theme.disabledText }
                    GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                                y: 10; name: "chevron-down"; width: 9; height: 9
                                color: pk._usable ? Theme.muted
                                                  : Theme.disabledText } }
        function openMenu() {
            if (pk.options.length === 0) return
            menu.model = pk.options.map(o => ({
                label: String(o), id: String(o),
                checked: String(o) === pk.value }))
            var p = pk.mapToItem(pk.Window.contentItem, 0, pk.height + 4)
            menu.openAt(p.x, p.y)
        }
        GlassContextMenu { id: menu
            onTriggered: (index, id) => pk.picked(id)
            // Overlay must cover the window, not this 28px capsule:
            // reparent to the window content item once laid out.
            Component.onCompleted: {
                menu.parent = pk.Window.contentItem
                menu.anchors.fill = menu.parent } }
        MouseArea { id: pkArea; anchors.fill: parent
                    hoverEnabled: pk._usable
                    enabled: pk._usable
                    cursorShape: Qt.ArrowCursor
                    onClicked: pk.openMenu() }
        activeFocusOnTab: pk._usable
        Keys.onSpacePressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat) pk.openMenu() }
        scale: pkArea.pressed && !Theme.reduceMotion
               ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        // Batch1027 F4: arrows open the popup (mac grammar); they
        // never commit a settings change sight-unseen.
        Keys.onDownPressed: pk.openMenu()
        Keys.onUpPressed: pk.openMenu()
        Accessible.role: Accessible.ComboBox
        Accessible.name: pk.label.length > 0
            ? qsTr("%1, %2").arg(pk.label).arg(pk.value) : pk.value
        Accessible.onPressAction: pk.openMenu()
    }

    // Label + capsule text field for the Proxies/DNS/VPN/802.1X
    // editors. Same field grammar as GlassTextField (batch402,
    // testing399 F1-F6): Tab-reachable, AT-named by its visible
    // label, disabled fades via tokens, label click focuses,
    // hover step, 2px app-accent focus ring + glow, accent
    // selection wash, accepted() for Apply-on-Return and
    // Edit-menu forwarding. Capsule shape/size unchanged.
    component ProxyField: Row {
        id: pf
        property string label: ""
        property string placeholder: ""
        property alias text: pfInput.text
        signal accepted()
        // Edit-menu compat: GlassWindow's Edit fallback calls
        // these on the focused item; forward to the inner input
        // (same surface as GlassTextField).
        function copy() { pfInput.copy() }
        function cut() { pfInput.cut() }
        function paste() { pfInput.paste() }
        function selectAll() { pfInput.selectAll() }
        function undo() { pfInput.undo() }
        function redo() { pfInput.redo() }
        function clear() { pfInput.text = "" }
        // Label takes its 190 slot only when it has text and
        // the row can spare it; narrower hosts shrink the
        // label (elided) instead of pushing the capsule out
        // of the row, and an empty label reserves nothing.
        readonly property real _labelW: pf.label.length === 0 ? 0
            : Math.min(190, Math.max(0, pf.width * 0.4))
        width: parent ? parent.width : 520; spacing: 12
        Text { textFormat: Text.PlainText; width: pf._labelW; visible: pf.label.length > 0
               text: pf.label
               color: pf.enabled ? Theme.text : Theme.disabledText
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight
               MouseArea { anchors.fill: parent
                   enabled: pf.enabled
                   cursorShape: Qt.ArrowCursor
                   onClicked: { Theme.noteMouseFocus()
                                pfInput.forceActiveFocus() } } }
        Rectangle { id: pfCapsule
            width: Math.max(0, pf.width - pf._labelW
                               - (pf._labelW > 0 ? pf.spacing : 0))
            height: 32; radius: 16
            color: !pf.enabled ? Theme.disabledCapsule
                 : pfInput.activeFocus ? Theme.content
                 : pfHover.containsMouse ? Theme.capsuleHover
                                         : Theme.capsule
            border.width: pfInput.activeFocus && pf.enabled ? 2 : 1
            border.color: pfInput.activeFocus && pf.enabled
                              ? Theme.appAccent
                        : pfHover.containsMouse && pf.enabled
                              ? Theme.separator : Theme.hairline
            Behavior on color {
                ColorAnimation { duration: Theme.hoverMs } }
            Behavior on border.color {
                ColorAnimation { duration: Theme.hoverMs } }
            // Focus glow, same recipe as GlassTextField.
            Rectangle { anchors.fill: parent; anchors.margins: -3
                radius: pfCapsule.radius + 3; color: "transparent"
                border.width: 3
                border.color: Qt.rgba(Theme.appAccent.r,
                    Theme.appAccent.g, Theme.appAccent.b, 0.28)
                visible: pfInput.activeFocus && pf.enabled; z: -1 }
            TextInput { id: pfInput; anchors.fill: parent
                anchors.leftMargin: 10; anchors.rightMargin: 10
                verticalAlignment: TextInput.AlignVCenter; clip: true
                activeFocusOnTab: pf.enabled
                color: pf.enabled ? Theme.text : Theme.disabledText
                font.family: Theme.font
                font.pixelSize: Theme.fontSize
                selectionColor: Theme.selection
                selectedTextColor: Theme.text
                cursorDelegate: Rectangle { width: 2
                    color: Theme.appAccent
                    visible: pfInput.activeFocus }
                Accessible.role: Accessible.EditableText
                Accessible.name: pf.label.length > 0 ? pf.label
                                                     : pf.placeholder
                onAccepted: pf.accepted() }
            Text { textFormat: Text.PlainText; visible: pfInput.text.length === 0
                anchors.left: parent.left; anchors.leftMargin: 10
                anchors.right: parent.right; anchors.rightMargin: 10
                elide: Text.ElideRight
                anchors.verticalCenter: parent.verticalCenter
                text: pf.placeholder
                color: pf.enabled ? Theme.muted : Theme.disabledText
                font.family: Theme.font
                font.pixelSize: Theme.fontSize }
            // Hover + I-beam over the whole capsule; press
            // forwards focus and places the cursor via the
            // input itself (GlassTextField pattern).
            MouseArea { id: pfHover; anchors.fill: parent
                hoverEnabled: true; acceptedButtons: Qt.NoButton
                cursorShape: pf.enabled ? Qt.IBeamCursor
                                        : Qt.ArrowCursor } } }

    component T1Row: Item {
        id: rw
        property var row: []
        property bool last: false
        property string ctx: ""
        signal navClicked(string title, string target)
        readonly property string label: (rw.row[0] || "").split("{app}").join(rw.ctx)
        // Auto-join aggregate is live: a mixed state reads as
        // "x of y", never as a bare off that hides partial state.
        readonly property string detail: (rw.row[1] || "")
            .split("{app}").join(rw.ctx)
            + (rw.row[3] === "wifiAutoJoin"
               ? (!Backend.wifiAutoJoinKnown
                  ? qsTr(" · saved networks could not be read")
                  : Backend.wifiAutoJoinTotal === 0
                    ? qsTr(" · no saved Wi-Fi networks yet")
                    : qsTr(" · %1 of %2 saved networks auto-join")
                          .arg(Backend.wifiAutoJoinCount)
                          .arg(Backend.wifiAutoJoinTotal))
               : rw.row[3] === "vpnAutoJoin"
                 ? (!Backend.vpnAutoJoinKnown
                    ? qsTr(" · saved VPN configurations could not be read")
                    : Backend.vpnAutoJoinTotal === 0
                      ? qsTr(" · no VPN configurations yet")
                      : qsTr(" · %1 of %2 auto-connect")
                            .arg(Backend.vpnAutoJoinCount)
                            .arg(Backend.vpnAutoJoinTotal))
               : rw.row[3] === "vpnAllTraffic"
                 ? (!Backend.vpnAllTrafficKnown
                    ? qsTr(" · saved VPN configurations could not be read")
                    : Backend.vpnAutoJoinTotal === 0
                      ? qsTr(" · no VPN configurations yet")
                      : qsTr(" · %1 of %2 send all traffic")
                            .arg(Backend.vpnAllTrafficCount)
                            .arg(Backend.vpnAutoJoinTotal))
               : rw.row[3] === "blockAll"
                 ? (Backend.blockAllKnown ? ""
                    : qsTr(" · state unknown — no firewall tool read yet"))
               : rw.row[3] === "fileSharing"
                 ? (Backend.fileSharingKnown ? ""
                    : qsTr(" · Samba not installed or not read yet"))
               : rw.row[3] === "mediaSharing"
                 ? (Backend.mediaSharingKnown ? ""
                    : qsTr(" · Rygel not installed or not read yet"))
               : rw.row[3] === "wakeSchedule"
                 ? " · " + Backend.wakeSchedule
               : rw.row[3] === "diskSleep"
                 ? (Backend.diskSleepKnown ? ""
                    : qsTr(" · no rotational disk read yet"))
               : rw.row[3] === "trackerBlock"
                 ? (Backend.trackerBlockKnown ? ""
                    : qsTr(" · hosts file not read yet"))
               : rw.row[3] === "signedAutoAllow"
                 ? (Backend.signedAutoAllowKnown ? ""
                    : qsTr(" · watcher timer not read yet"))
               : rw.row[3] === "vpnKillSwitch"
                 ? (Backend.vpnKillSwitchKnown ? ""
                    : qsTr(" · state unknown — unit not read yet"))
               : rw.row[3] === "ignoreAutoDns"
                 ? (rw.netInfo("ignoreAutoDnsKnown") === true ? ""
                    : qsTr(" · state unknown — no active connection read yet"))
               : rw.row[3] === "mdns"
                 ? (rw.netInfo("mdnsKnown") === true ? ""
                    : qsTr(" · state unknown — systemd-resolved not read yet"))
               : rw.row[3] === "llmnr"
                 ? (rw.netInfo("llmnrKnown") === true ? ""
                    : qsTr(" · state unknown — systemd-resolved not read yet"))
               : rw.row[3] === "cupsRemoteAdmin"
                 ? (Backend.cupsRemoteAdminKnown ? ""
                    : qsTr(" · CUPS not installed or not read yet"))
               : rw.row[3] === "cupsRemoteAny"
                 ? (Backend.cupsRemoteAnyKnown ? ""
                    : qsTr(" · CUPS not installed or not read yet"))
               : rw.row[3] === "wifiHidden"
                 ? (rw.netInfo("wifiHiddenKnown") === true ? ""
                    : qsTr(" · join a network first"))
               : rw.row[3] === "neverDefault"
                 ? (rw.netInfo("neverDefaultKnown") === true ? ""
                    : qsTr(" · state unknown — no active connection read yet"))
               : rw.row[3] === "hotspotIsolation"
                 ? (rw.netInfo("hotspotIsolationKnown") === true
                    ? ""
                    : qsTr(" · start the hotspot once to use this"))
               : rw.row[3] === "btPairable"
                 ? (Backend.bluetoothPairableKnown ? ""
                    : qsTr(" · state unknown — BlueZ not read yet"))
               : rw.row[3] === "dhcpHostname"
                 ? (rw.netInfo("dhcpHostnameKnown") === true ? ""
                    : qsTr(" · state unknown — no active connection read yet"))
               : rw.row[3] === "dhcp6Hostname"
                 ? (rw.netInfo("dhcp6HostnameKnown") === true ? ""
                    : qsTr(" · state unknown — no active connection read yet"))
               : rw.row[3] === "ignoreAutoRoutes"
                 ? (rw.netInfo("ignoreAutoRoutesKnown") === true ? ""
                    : qsTr(" · state unknown — no active connection read yet"))
               : rw.row[3] === "ignoreAutoRoutes6"
                 ? (rw.netInfo("ignoreAutoRoutes6Known") === true ? ""
                    : qsTr(" · state unknown — no active connection read yet"))
               : rw.row[3] === "wifiScanRandMac"
                 ? (rw.netInfo("wifiScanRandMacKnown") === true ? ""
                    : qsTr(" · join a network first"))
               : rw.row[3] === "cupsDebugLogging"
                 ? (Backend.cupsDebugLoggingKnown ? ""
                    : qsTr(" · CUPS not installed or not read yet"))
               : rw.row[3] === "cupsUserCancelAny"
                 ? (Backend.cupsUserCancelAnyKnown ? ""
                    : qsTr(" · CUPS not installed or not read yet"))
               : "")
        readonly property string kind: rw.row[2] || "info"
        readonly property string key: (rw.row[3] || "").split("{app}").join(rw.ctxSlug())
        readonly property var def: rw.row[4]
        readonly property string target: rw.row[5] || ""
        // batch832 (Testing829 F3/F7/F8/F10): RTL mirror, empty/
        // unknown fallback, double-activation dedupe, {app} slug
        // hash so non-ASCII app names never share one pref key.
        readonly property bool rtl:
            Qt.application.layoutDirection === Qt.RightToLeft
        readonly property bool emptyRow: rw.row.length === 0
                                         || rw.label.length === 0
        readonly property bool knownKind: ["nav", "action", "toggle",
            "realToggle", "sharedToggle", "focusToggle",
            "privacyMaster", "picker", "realPicker", "sharedPicker",
            "focusPicker", "defaultApp", "slider", "realSlider",
            "check", "realCheck", "info", "realInfo", "text",
            "realText", "formText"].indexOf(rw.kind) >= 0
        property real _lastNav: 0
        function ctxSlug() {
            var s = rw.ctx.toLowerCase().replace(/[^a-z0-9]+/g, "-")
            if (/[a-z0-9]/.test(s)) return s
            var h = 0
            for (var i = 0; i < rw.ctx.length; ++i)
                h = (h * 31 + rw.ctx.charCodeAt(i)) >>> 0
            return rw.ctx.length > 0 ? "app-" + h.toString(36) : s }
        function activateNav() {
            var now = Date.now()
            if (now - rw._lastNav < 350) return
            rw._lastNav = now
            rw.navClicked(rw.label, rw.target) }
        // Rows the shell consumes live in the shared store under a
        // different key (MenuBar.qml reads menu-bar-bluetooth).
        // Duplicate rows unify onto one shared key: firewall-*
        // duplicates System, sharing-* duplicates Personal, the
        // VPN add-form rows duplicate the VPN page rows, and the
        // advanced known-network order duplicates Preferred order.
        // Wi-Fi notify and VPN menu-bar status are enforced live
        // by the shell from this shared store. Limit IP address
        // tracking and signed-software auto-allow are realToggle
        // rows now (hosts block / firewalld watcher), so they no
        // longer write a saved choice here.
        readonly property string sharedKey:
            rw.key === "bt-advanced-show-bluetooth-in-menu-bar"
                ? "menu-bar-bluetooth"
            : rw.key === "wi-fi-notify-when-a-known-network-is-available"
                ? "wi-fi-notify-when-a-known-network-is-available"
            : rw.key === "vpn-show-vpn-status-in-menu-bar"
              || rw.key === "vpn-add-show-in-menu-bar"
                ? "vpn-show-vpn-status-in-menu-bar"
            : rw.key === "vpn-add-disconnect-when-switching-users"
                ? "vpn-disconnect-when-switching-users"
            : rw.key === "wifi-advanced-known-network-order"
                ? "wifi-known-preferred-order"
            : rw.key.indexOf("firewall-") === 0
              || rw.key.indexOf("sharing-") === 0
                ? rw.key : ""
        function getPref(fallback) {
            if (rw.sharedKey.length > 0) {
                var v = Backend.sharedGet("customize/" + rw.sharedKey,
                                          null)
                return v === null || v === undefined
                    ? Backend.prefGet("glass-settings-team1", rw.key,
                                      fallback) : v
            }
            return Backend.prefGet("glass-settings-team1", rw.key,
                                   fallback)
        }
        function setPref(value) {
            if (rw.sharedKey.length > 0)
                Backend.sharedSet("customize/" + rw.sharedKey, value)
            else
                Backend.prefSet("glass-settings-team1", rw.key, value)
            root.prefRev++
        }
        width: parent ? parent.width : 520
        visible: !rw.emptyRow
        LayoutMirroring.enabled: rw.rtl
        LayoutMirroring.childrenInherit: true
        implicitHeight: rw.emptyRow ? 0
            : Math.max(44, rwText.implicitHeight + 16)
        readonly property bool navRow: rw.kind === "nav"
                                       || rw.kind === "action"
        activeFocusOnTab: rw.navRow
        Keys.onSpacePressed: (event) => { if (!event.isAutoRepeat && rw.navRow) rw.activateNav() }
        Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat && rw.navRow) rw.activateNav() }
        Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat && rw.navRow) rw.activateNav() }
        Rectangle { anchors.fill: parent; radius: Theme.radiusRow
                    color: rwArea.pressed && rwArea.containsMouse ? Theme.selection
                         : rwArea.containsMouse ? Theme.hover
                                                : "transparent"
                    border.width: rw.activeFocus ? Theme.focusRingWidth : 0
                    border.color: Theme.focusRing
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } } }
        function sleepLabel(raw) {
            return raw === "suspend" ? qsTr("Sleep")
                : raw === "hibernate" ? qsTr("Hibernate")
                : raw === "lock" ? qsTr("Lock")
                : raw === "ignore" ? qsTr("Do nothing")
                : raw === "poweroff" ? qsTr("Shut down")
                : (raw || qsTr("Unknown")) }
        function netInfo(key) {
            var info = Backend.networkInfo
            return info[key]
        }
        function btTrusted() {
            return rw.netInfo2(Backend.bluetoothDeviceDetails,
                               "trusted") === true
        }
        function netInfo2(map, key) { return map[key] }
        function proxyVal(key) {
            var p = Backend.proxySettings; return p[key] }
        function realValue(k) {
            if (k === "firewall") return Backend.firewallStatus
            if (k === "proxyHttp")
                return rw.proxyVal("http") || qsTr("Not set")
            if (k === "proxyHttps")
                return rw.proxyVal("https") || qsTr("Not set")
            if (k === "proxySocks")
                return rw.proxyVal("socks") || qsTr("Not set")
            if (k === "proxyPac")
                return rw.proxyVal("pacUrl") || qsTr("Not set")
            if (k === "proxyNoProxy")
                return rw.proxyVal("noProxy") || qsTr("Not set")
            if (k === "energy") return Backend.energyStatus
            if (k === "governor") return Backend.cpuGovernor
            if (k === "hostname") return Backend.hostName
            if (k === "os") return Backend.osName
            if (k === "kernel") return Backend.kernel
            if (k === "arch") return Backend.cpuArch
            if (k === "qt") return Backend.qtVersion
            if (k === "user") return Backend.userName
            if (k === "home") return Backend.homePath
            if (k === "uptime") return Backend.uptime
            if (k === "memory") return Backend.memory
            if (k === "processor") return Backend.processor
            if (k === "graphics") return Backend.graphics
            if (k === "displaySummary") return Backend.displaySummary
            if (k === "storageSummary") return Backend.storageSummary
            if (k === "dateTime") return Backend.dateTime
            if (k === "language") return Backend.language
            if (k === "trash") return Backend.trashSize
            if (k === "browser") return Backend.defaultBrowser
            if (k === "batteryHealth")
                return !Backend.batteryInfo.present
                    ? qsTr("No battery")
                    : Backend.batteryInfo.healthPercent >= 0
                      ? qsTr("%1% of design capacity")
                            .arg(Backend.batteryInfo.healthPercent)
                      : qsTr("Not reported")
            if (k === "batteryCycles")
                return Backend.batteryInfo.cycleCount >= 0
                    ? String(Backend.batteryInfo.cycleCount)
                    : qsTr("Not reported")
            if (k === "batteryCondition")
                return !Backend.batteryInfo.present
                    ? qsTr("No battery detected")
                    : Backend.batteryInfo.status.length > 0
                      ? Backend.batteryInfo.status
                            + (Backend.batteryInfo.percent >= 0
                               ? " · " + Backend.batteryInfo.percent + "%"
                               : "")
                      : qsTr("Unknown")
            if (k === "sleepIdle")
                return Backend.sleepSettings.IdleAction
                    + " (" + Backend.sleepSettings.IdleActionSec + ")"
            if (k === "sleepLid")
                return Backend.sleepSettings.HandleLidSwitch
            if (k === "sleepPowerKey")
                return Backend.sleepSettings.HandlePowerKey
            if (k === "btDevName")
                return Backend.bluetoothDeviceDetails.name
                    || root.btDeviceName || qsTr("Not read yet")
            if (k === "btDevAddress")
                return Backend.bluetoothDeviceDetails.address
                    || root.btDeviceAddress
            if (k === "btDevBattery")
                return Backend.bluetoothDeviceDetails.batteryPercent >= 0
                    ? Backend.bluetoothDeviceDetails.batteryPercent + "%"
                    : qsTr("Not reported")
            if (k === "btDevPaired")
                return Backend.bluetoothDeviceDetails.paired
                    ? qsTr("Yes") : qsTr("No")
            if (k === "btDevConnected")
                return Backend.bluetoothDeviceDetails.connected
                    ? qsTr("Yes") : qsTr("No")
            if (k === "btDevTrusted")
                return Backend.bluetoothDeviceDetails.trusted
                    ? qsTr("Yes") : qsTr("No")
            if (k === "btController")
                return Backend.bluetoothController.length > 0
                    ? Backend.bluetoothController : qsTr("No controller found")
            if (k === "netIp")
                return Backend.networkInfo.ipv4 || qsTr("Not connected")
            if (k === "netSubnet")
                return Backend.networkInfo.subnet || qsTr("Not connected")
            if (k === "netGateway")
                return Backend.networkInfo.gateway || qsTr("Not connected")
            if (k === "netMac")
                return Backend.networkInfo.mac || qsTr("Not connected")
            if (k === "netDns")
                return Backend.networkInfo.dns || qsTr("None reported")
            if (k === "netDomain")
                return Backend.networkInfo.domain || qsTr("None reported")
            if (k === "hotspotSsid")
                return Backend.hotspotSsid.length > 0
                    ? Backend.hotspotSsid : qsTr("Not run yet")
            if (k === "hotspotClients") return Backend.hotspotClients
            if (k === "btPairing") return Backend.btPairingAgent
            if (k === "btAddress")
                return Backend.bluetoothAddress.length > 0
                    ? Backend.bluetoothAddress
                    : qsTr("No controller found")
            if (k === "netStatus") {
                var st = Backend.networkInfo.state
                var cn = Backend.networkInfo.connection
                return st ? (cn ? cn + " · " + st : st)
                          : qsTr("Not connected") }
            if (k === "linkSpeed")
                return Backend.networkInfo.linkSpeed
                    || qsTr("Not reported")
            if (k === "wifiSecurity")
                return Backend.networkInfo.wifiSecurity
                    || qsTr("Not connected")
            if (k === "vpnApps") return Backend.vpnAppsStatus
            if (k === "energyByApp") return Backend.energyByApp
            if (k === "sharedFolders") return Backend.sharedFolders
            if (k === "screenSharingPassword")
                return Backend.screenSharingPassword.length > 0
                    ? Backend.screenSharingPassword
                    : qsTr("Not run yet")
            if (k === "hotspotPassword")
                return Backend.hotspotPassword.length > 0
                    ? Backend.hotspotPassword : qsTr("Not run yet")
            if (k === "batteryHistory")
                return Backend.batteryHistory.length > 0
                    ? Backend.batteryHistory : qsTr("Not read yet")
            if (k === "wifiState")
                return !Backend.wifiStateKnown ? qsTr("State unknown")
                    : Backend.wifiBusy ? qsTr("Working…")
                    : Backend.wifiEnabled
                      ? (Backend.wifiNetworks.length === 1
                         ? qsTr("1 network found")
                         : qsTr("%1 networks found")
                               .arg(Backend.wifiNetworks.length))
                      : qsTr("Wi-Fi is off")
            return ""
        }
        Column { id: rwText
            anchors.left: parent.left; anchors.leftMargin: 14
            anchors.right: rwControl.left; anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter; spacing: 1
            Text { textFormat: Text.PlainText; width: parent.width; text: rw.label; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   elide: Text.ElideRight }
            Text { textFormat: Text.PlainText; visible: rw.detail.length > 0; width: parent.width
                   text: rw.detail; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   wrapMode: Text.WordWrap; maximumLineCount: 3
                   lineHeight: 1.18
                   elide: Text.ElideRight } }
        Row { id: rwControl
            anchors.right: parent.right; anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter; spacing: 8
            Loader { active: rw.kind === "toggle"
                     sourceComponent: Component {
            GlassToggle { visible: rw.kind === "toggle"
                label: rw.label
                property bool val: { var rev = root.prefRev
                    return rw.kind === "toggle"
                    ? rw.getPref(rw.def) : false }
                on: val
                onToggled: v => rw.setPref(v) }
                     } }
            Loader { active: rw.kind === "realToggle"
                     sourceComponent: Component {
            GlassToggle { visible: rw.kind === "realToggle"
                label: rw.label
                on: rw.key === "wifi" ? Backend.wifiEnabled
                  : rw.key === "bt" ? Backend.bluetoothPowered
                  : rw.key === "btdisc" ? Backend.bluetoothDiscoverable
                  : rw.key === "airplane" ? Backend.airplaneMode
                  : rw.key === "metered"
                      ? rw.netInfo("metered") === true
                  : rw.key === "wifiAutoJoin" ? Backend.wifiAutoJoinAll
                  : rw.key === "hotspot" ? Backend.hotspotActive
                  : rw.key === "ssh" ? Backend.sshActive
                  : rw.key === "preventSleep" ? Backend.preventSleep
                  : rw.key === "dnssec"
                      ? rw.netInfo("dnssec") === true
                  : rw.key === "ignoreAutoDns"
                      ? rw.netInfo("ignoreAutoDns") === qsTr("On")
                  : rw.key === "mdns"
                      ? rw.netInfo("mdns") === true
                  : rw.key === "llmnr"
                      ? rw.netInfo("llmnr") === true
                  : rw.key === "cupsRemoteAdmin"
                      ? Backend.cupsRemoteAdmin
                  : rw.key === "vpnAutoJoin" ? Backend.vpnAutoJoinAll
                  : rw.key === "vpnAllTraffic" ? Backend.vpnAllTraffic
                  : rw.key === "printerSharing"
                      ? Backend.printerSharing
                  : rw.key === "bluetoothSharing"
                      ? Backend.bluetoothSharing
                  : rw.key === "firewall" ? Backend.firewallEnabled
                  : rw.key === "dimOnBattery" ? Backend.dimOnBattery
                  : rw.key === "btWake" ? Backend.bluetoothWakeEnabled
                  : rw.key === "stealth" ? Backend.stealthEnabled
                  : rw.key === "blockAll" ? Backend.blockAllEnabled
                  : rw.key === "fileSharing" ? Backend.fileSharing
                  : rw.key === "mediaSharing" ? Backend.mediaSharing
                  : rw.key === "hotspotPowerSaving"
                      ? Backend.hotspotPowerSaving
                  : rw.key === "vpnKillSwitch"
                      ? Backend.vpnKillSwitch
                  : rw.key === "vpnDiscSwitch"
                      ? Backend.vpnDisconnectOnSwitch
                  : rw.key === "vpnMetered"
                      ? Backend.vpnOverMetered
                  : rw.key === "btShare"
                      ? Backend.bluetoothInternetSharing
                  : rw.key === "btAutoSwitch"
                      ? Backend.btAudioAutoSwitch
                  : rw.key === "videoBattery"
                      ? Backend.videoStreamingOnBattery
                  : rw.key === "fwAc"
                      ? Backend.restartAfterPowerFailure
                  : rw.key === "fwLid"
                      ? Backend.startUpOnLidOpen
                  : rw.key === "screenSharing"
                      ? Backend.screenSharing
                  : rw.key === "remoteMgmt"
                      ? Backend.remoteManagement
                  : rw.key === "optimisedCharging"
                      ? Backend.chargeLimitKnown
                        && Backend.chargeLimit <= 0.8
                  : rw.key === "trackerBlock" ? Backend.trackerBlock
                  : rw.key === "signedAutoAllow"
                      ? Backend.signedAutoAllow
                  : rw.key === "diskSleep" ? Backend.diskSleep
                  : rw.key === "wakeSchedule"
                      ? Backend.wakeScheduleOn
                  : rw.key === "dot1xAuto"
                      ? rw.netInfo("dot1xAutoJoin") === true
                  : rw.key === "wifiHidden"
                      ? rw.netInfo("wifiHidden") === qsTr("On")
                  : rw.key === "neverDefault"
                      ? rw.netInfo("neverDefault") === qsTr("On")
                  : rw.key === "hotspotIsolation"
                      ? rw.netInfo("hotspotIsolation") === qsTr("On")
                  : rw.key === "cupsRemoteAny"
                      ? Backend.cupsRemoteAny
                  : rw.key === "btPairable"
                      ? Backend.bluetoothPairable
                  : rw.key === "dhcpHostname"
                      ? rw.netInfo("dhcpHostname") === qsTr("On")
                  : rw.key === "dhcp6Hostname"
                      ? rw.netInfo("dhcp6Hostname") === qsTr("On")
                  : rw.key === "ignoreAutoRoutes"
                      ? rw.netInfo("ignoreAutoRoutes") === qsTr("On")
                  : rw.key === "ignoreAutoRoutes6"
                      ? rw.netInfo("ignoreAutoRoutes6") === qsTr("On")
                  : rw.key === "wifiScanRandMac"
                      ? rw.netInfo("wifiScanRandMac") === qsTr("On")
                  : rw.key === "cupsDebugLogging"
                      ? Backend.cupsDebugLogging
                  : rw.key === "cupsUserCancelAny"
                      ? Backend.cupsUserCancelAny
                  : rw.key === "btPause"
                      ? Backend.btPauseOnDisconnect
                  : rw.key === "btAuto" ? rw.btTrusted()
                  : rw.key === "soundOutMute" ? Backend.outputMuted
                  : rw.key === "reduceMotion" ? Prefs.reduceMotion
                  : rw.key === "reduceTransparency" ? Prefs.reduceTransparency
                  : rw.key === "soundInMute" ? Backend.inputMuted : false
                onToggled: v => {
                    if (rw.key === "wifi") Backend.setWifiEnabled(v)
                    else if (rw.key === "bt") Backend.setBluetoothPowered(v)
                    else if (rw.key === "btdisc") Backend.setBluetoothDiscoverable(v)
                    else if (rw.key === "airplane") Backend.setAirplaneMode(v)
                    else if (rw.key === "metered") Backend.setMetered(v)
                    else if (rw.key === "wifiAutoJoin")
                        Backend.setWifiAutoJoinKnown(v)
                    else if (rw.key === "hotspot") Backend.setHotspot(v)
                    else if (rw.key === "ssh") Backend.setSshActive(v)
                    else if (rw.key === "preventSleep") Backend.setPreventSleep(v)
                    else if (rw.key === "dnssec") Backend.setDnssec(v)
                    else if (rw.key === "ignoreAutoDns")
                        Backend.setIgnoreAutoDns(v)
                    else if (rw.key === "mdns") Backend.setMdns(v)
                    else if (rw.key === "llmnr") Backend.setLlmnr(v)
                    else if (rw.key === "cupsRemoteAdmin")
                        Backend.setCupsRemoteAdmin(v)
                    else if (rw.key === "vpnAutoJoin")
                        Backend.setVpnAutoJoin(v)
                    else if (rw.key === "vpnAllTraffic")
                        Backend.setVpnSendAllTraffic(v)
                    else if (rw.key === "printerSharing")
                        Backend.setPrinterSharing(v)
                    else if (rw.key === "bluetoothSharing")
                        Backend.setBluetoothSharing(v)
                    else if (rw.key === "firewall")
                        Backend.setFirewallEnabled(v)
                    else if (rw.key === "dimOnBattery")
                        Backend.setDimOnBattery(v)
                    else if (rw.key === "btWake")
                        Backend.setBluetoothWake(v)
                    else if (rw.key === "stealth")
                        Backend.setStealthMode(v)
                    else if (rw.key === "blockAll")
                        Backend.setBlockAllIncoming(v)
                    else if (rw.key === "fileSharing")
                        Backend.setFileSharing(v)
                    else if (rw.key === "mediaSharing")
                        Backend.setMediaSharing(v)
                    else if (rw.key === "hotspotPowerSaving")
                        Backend.setHotspotPowerSaving(v)
                    else if (rw.key === "vpnKillSwitch")
                        Backend.setVpnKillSwitch(v)
                    else if (rw.key === "vpnDiscSwitch")
                        Backend.setVpnDisconnectOnSwitch(v)
                    else if (rw.key === "vpnMetered")
                        Backend.setVpnOverMetered(v)
                    else if (rw.key === "btShare")
                        Backend.setBluetoothInternetSharing(v)
                    else if (rw.key === "btAutoSwitch")
                        Backend.setBtAudioAutoSwitch(v)
                    else if (rw.key === "videoBattery")
                        Backend.setVideoStreamingOnBattery(v)
                    else if (rw.key === "fwAc")
                        Backend.setRestartAfterPowerFailure(v)
                    else if (rw.key === "fwLid")
                        Backend.setStartUpOnLidOpen(v)
                    else if (rw.key === "screenSharing")
                        Backend.setScreenSharing(v)
                    else if (rw.key === "remoteMgmt")
                        Backend.setRemoteManagement(v)
                    else if (rw.key === "optimisedCharging")
                        Backend.setOptimisedCharging(v)
                    else if (rw.key === "trackerBlock")
                        Backend.setTrackerBlock(v)
                    else if (rw.key === "signedAutoAllow")
                        Backend.setSignedAutoAllow(v)
                    else if (rw.key === "diskSleep")
                        Backend.setDiskSleep(v)
                    else if (rw.key === "wakeSchedule")
                        Backend.setWakeSchedule(v)
                    else if (rw.key === "dot1xAuto")
                        Backend.setDot1xAutoJoin(v)
                    else if (rw.key === "wifiHidden")
                        Backend.setWifiHidden(v)
                    else if (rw.key === "neverDefault")
                        Backend.setNeverDefault(v)
                    else if (rw.key === "hotspotIsolation")
                        Backend.setHotspotIsolation(v)
                    else if (rw.key === "cupsRemoteAny")
                        Backend.setCupsRemoteAny(v)
                    else if (rw.key === "btPairable")
                        Backend.setBluetoothPairable(v)
                    else if (rw.key === "dhcpHostname")
                        Backend.setDhcpHostname(v)
                    else if (rw.key === "dhcp6Hostname")
                        Backend.setDhcp6Hostname(v)
                    else if (rw.key === "ignoreAutoRoutes")
                        Backend.setIgnoreAutoRoutes(v)
                    else if (rw.key === "ignoreAutoRoutes6")
                        Backend.setIgnoreAutoRoutes6(v)
                    else if (rw.key === "wifiScanRandMac")
                        Backend.setWifiScanRandMac(v)
                    else if (rw.key === "cupsDebugLogging")
                        Backend.setCupsDebugLogging(v)
                    else if (rw.key === "cupsUserCancelAny")
                        Backend.setCupsUserCancelAny(v)
                    else if (rw.key === "btPause")
                        Backend.setBtPauseOnDisconnect(v)
                    else if (rw.key === "btAuto")
                        Backend.bluetoothDeviceAction(
                            v ? "trust" : "untrust", root.btDeviceAddress)
                    else if (rw.key === "soundOutMute") Backend.setOutputMuted(v)
                    else if (rw.key === "reduceMotion") {
                        Prefs.reduceMotion = v; Theme.reduceMotion = v }
                    else if (rw.key === "reduceTransparency") {
                        Prefs.reduceTransparency = v
                        Theme.reduceTransparency = v }
                    else if (rw.key === "soundInMute") Backend.setInputMuted(v) } }
                     } }
            Loader { active: rw.kind === "picker"
                     sourceComponent: Component {
            Picker { visible: rw.kind === "picker"
                label: rw.label
                options: rw.kind === "picker" ? rw.def : []
                // Known-network order (both rows, one setting) is
                // real: value settles on the order derived from
                // NetworkManager priorities on re-read, the saved
                // pref is only the pre-read fallback.
                readonly property bool isKnownOrder:
                    rw.key === "wifi-known-preferred-order"
                    || rw.key === "wifi-advanced-known-network-order"
                property string val: { var rev = root.prefRev
                    if (rw.kind !== "picker") return ""
                    if (isKnownOrder
                            && Backend.knownWifiOrder.length > 0)
                        return Backend.knownWifiOrder
                    return Backend.prefGet("glass-settings-team1",
                        isKnownOrder ? "wifi-known-preferred-order"
                                     : rw.key, rw.def[0]) }
                value: val
                onPicked: v => {
                    if (isKnownOrder) {
                        Backend.prefSet("glass-settings-team1",
                            "wifi-known-preferred-order", v)
                        Backend.setKnownWifiOrder(v)
                    } else
                        Backend.prefSet("glass-settings-team1",
                                        rw.key, v)
                    root.prefRev++ } }
                     } }
            Loader { active: rw.kind === "realPicker"
                     sourceComponent: Component {
            Picker { visible: rw.kind === "realPicker"
                label: rw.label
                // Power profile ids come from powerprofilesctl;
                // discoverable timeout is BlueZ seconds. Labels are
                // display text; the handler maps back to the real
                // value and the control settles on the re-read state.
                options: rw.key === "sleepLid"
                    || rw.key === "sleepLidExternal"
                    || rw.key === "sleepPowerKey" ? rw.def
                    : rw.key === "governor"
                    ? Backend.cpuGovernorOptions
                    : rw.key === "wakeDays"
                    || rw.key === "wakeTime"
                    || rw.key === "powerAction"
                    || rw.key === "powerTime" ? rw.def
                    : rw.key === "powerProfile"
                    ? Array.from(Backend.powerProfiles).map(
                          p => p === "power-saver" ? qsTr("Power Saver")
                               : p === "balanced" ? qsTr("Balanced")
                               : p === "performance"
                                 ? qsTr("Performance") : p)
                    : rw.key === "privateAddr"
                      ? [qsTr("Rotating"), qsTr("Fixed"), qsTr("Off")]
                    : rw.key === "wakeOnLan"
                      ? [qsTr("Never"), qsTr("Magic packet")]
                    : rw.key === "askJoin"
                      ? [qsTr("Notify"), qsTr("Ask"),
                         qsTr("Off")]
                    : rw.key === "askHotspots"
                      ? [qsTr("Never"), qsTr("Ask"),
                         qsTr("Automatic")]
                    : rw.key === "hotspotBand"
                      ? [qsTr("Automatic"), qsTr("5 GHz"),
                         qsTr("2.4 GHz")]
                    : rw.key === "hotspotShareFrom"
                      ? [qsTr("Ethernet"), qsTr("Wi-Fi")]
                    : rw.key === "serviceOrder"
                      ? [qsTr("Ethernet first"), qsTr("Wi-Fi first"),
                         qsTr("Manual order")]
                    : rw.key === "ipv4Method"
                      ? [qsTr("Using DHCP"), qsTr("Manually"),
                         qsTr("Off")]
                    : rw.key === "ipv6Method"
                      ? [qsTr("Automatically"), qsTr("Manually"),
                         qsTr("Link-local only"), qsTr("Off")]
                    : rw.key === "mtu"
                      ? [qsTr("Automatic (1500)"), "1492",
                         qsTr("9000 (Jumbo)")]
                    : rw.key === "dnsOverTls"
                      ? [qsTr("Default"), qsTr("Off"),
                         qsTr("Opportunistic (DoT)"),
                         qsTr("Strict (DoT)")]
                    : rw.key === "ipv6Privacy"
                      ? [qsTr("Default"), qsTr("Off"),
                         qsTr("Prefer public address"),
                         qsTr("Prefer temporary address")]
                    : rw.key === "autoPriority"
                      ? [qsTr("Low"), qsTr("Normal"), qsTr("High")]
                    : rw.key === "reconnectRetries"
                      ? [qsTr("Default"), qsTr("1 try"),
                         qsTr("4 tries"), qsTr("10 tries")]
                    : rw.key === "wifiBand"
                      ? [qsTr("Automatic"), qsTr("5 GHz"),
                         qsTr("2.4 GHz")]
                    : rw.key === "wifiPowersave"
                      ? [qsTr("Default"), qsTr("On"), qsTr("Off"),
                         qsTr("Driver default")]
                    : rw.key === "ipv6AddrGen"
                      ? [qsTr("Default"), qsTr("Stable privacy"),
                         qsTr("EUI-64 (hardware)")]
                    : rw.key === "dhcpTimeout"
                      ? [qsTr("Default"), qsTr("15 seconds"),
                         qsTr("45 seconds"), qsTr("90 seconds")]
                    : rw.key === "authRetries"
                      ? [qsTr("Default"), qsTr("1 try"),
                         qsTr("3 tries"), qsTr("5 tries")]
                    : rw.key === "dot1xAuth"
                      ? [qsTr("PEAP"), qsTr("TLS (certificate)"),
                         qsTr("TTLS"), qsTr("LEAP")]
                    : rw.key === "btAudioProfile"
                      ? [qsTr("High quality (A2DP)"),
                         qsTr("Calls (HFP)")]
                    : rw.key === "btNoise" || rw.key === "btMicChannel"
                      ? rw.def
                    : rw.key === "netProfile"
                      ? [qsTr("Private"), qsTr("Public")]
                    : rw.key === "proxyMode"
                      ? [qsTr("Off"), qsTr("Manual"),
                         qsTr("Automatic (PAC)"),
                         qsTr("Auto-discovery (WPAD)"),
                         qsTr("Environment variables")]
                    : rw.key === "btTimeout" ? [qsTr("Always"), qsTr("1 minute"),
                       qsTr("5 minutes"), qsTr("10 minutes")] : []
                value: rw.key === "sleepLid"
                    ? rw.sleepLabel(Backend.sleepSettings.HandleLidSwitch)
                    : rw.key === "sleepLidExternal"
                    ? rw.sleepLabel(
                          Backend.sleepSettings
                              .HandleLidSwitchExternalPower)
                    : rw.key === "sleepPowerKey"
                    ? rw.sleepLabel(Backend.sleepSettings.HandlePowerKey)
                    : rw.key === "governor" ? Backend.cpuGovernor
                    : rw.key === "wakeDays"
                    ? Backend.wakeScheduleDays
                    : rw.key === "wakeTime"
                      ? Backend.wakeScheduleTime
                    : rw.key === "powerAction"
                      ? Backend.powerScheduleAction
                    : rw.key === "powerTime"
                      ? Backend.powerScheduleTime
                    : rw.key === "privateAddr"
                    ? (rw.netInfo("privateAddress") || qsTr("Unknown"))
                    : rw.key === "wakeOnLan"
                      ? (rw.netInfo("wakeOnLan") || qsTr("Unknown"))
                    : rw.key === "askJoin"
                    ? (Backend.askToJoinNetworks.length > 0
                       ? Backend.askToJoinNetworks
                       : qsTr("Unknown"))
                    : rw.key === "askHotspots"
                    ? (Backend.askToJoinHotspots.length > 0
                       ? Backend.askToJoinHotspots
                       : qsTr("Unknown"))
                    : rw.key === "hotspotBand" ? Backend.hotspotBand
                    : rw.key === "hotspotShareFrom"
                      ? (Backend.hotspotShareFrom.length > 0
                         ? Backend.hotspotShareFrom
                         : qsTr("Unknown"))
                    : rw.key === "serviceOrder"
                      ? (Backend.serviceOrder.length > 0
                         ? Backend.serviceOrder : qsTr("Unknown"))
                    : rw.key === "ipv4Method"
                      ? (rw.netInfo("ipv4Method") || qsTr("Unknown"))
                    : rw.key === "ipv6Method"
                      ? (rw.netInfo("ipv6Method") || qsTr("Unknown"))
                    : rw.key === "mtu"
                      ? (rw.netInfo("mtu") || qsTr("Unknown"))
                    : rw.key === "dnsOverTls"
                      ? (rw.netInfo("dnsOverTls") || qsTr("Unknown"))
                    : rw.key === "ipv6Privacy"
                      ? (rw.netInfo("ipv6Privacy") || qsTr("Unknown"))
                    : rw.key === "autoPriority"
                      ? (rw.netInfo("autoPriority") || qsTr("Unknown"))
                    : rw.key === "reconnectRetries"
                      ? (rw.netInfo("reconnectRetries")
                         || qsTr("Unknown"))
                    : rw.key === "wifiBand"
                      ? (rw.netInfo("wifiBand") || qsTr("Unknown"))
                    : rw.key === "wifiPowersave"
                      ? (rw.netInfo("wifiPowersave")
                         || qsTr("Unknown"))
                    : rw.key === "ipv6AddrGen"
                      ? (rw.netInfo("ipv6AddrGen")
                         || qsTr("Unknown"))
                    : rw.key === "dhcpTimeout"
                      ? (rw.netInfo("dhcpTimeout")
                         || qsTr("Unknown"))
                    : rw.key === "authRetries"
                      ? (rw.netInfo("authRetries")
                         || qsTr("Unknown"))
                    : rw.key === "netProfile"
                      ? (rw.netInfo("zone") || qsTr("Unknown"))
                    : rw.key === "dot1xAuth"
                      ? (rw.netInfo("dot1xEap") || qsTr("Not set"))
                    : rw.key === "proxyMode"
                      ? rw.proxyVal("mode")
                    : rw.key === "btAudioProfile"
                      ? (Backend.bluetoothAudioProfile.length > 0
                         ? Backend.bluetoothAudioProfile
                         : qsTr("No audio card"))
                    : rw.key === "btNoise"
                      ? (Backend.btNoiseKnown
                         ? Backend.btNoiseControl
                         : qsTr("Unknown"))
                    : rw.key === "btMicChannel"
                      ? (Backend.btNoiseKnown
                         ? Backend.btMicChannel
                         : qsTr("Unknown"))
                    : rw.key === "powerProfile"
                    ? (Backend.powerProfile === "power-saver"
                       ? qsTr("Power Saver")
                       : Backend.powerProfile === "balanced"
                         ? qsTr("Balanced")
                         : Backend.powerProfile === "performance"
                           ? qsTr("Performance")
                           : Backend.powerProfile.length > 0
                             ? Backend.powerProfile
                             : qsTr("Unknown"))
                    : rw.key !== "btTimeout" ? qsTr("Unknown")
                      : Backend.bluetoothDiscoverableTimeout === 0
                      ? qsTr("Always")
                      : Backend.bluetoothDiscoverableTimeout === 60
                        ? qsTr("1 minute")
                        : Backend.bluetoothDiscoverableTimeout === 300
                          ? qsTr("5 minutes")
                          : Backend.bluetoothDiscoverableTimeout === 600
                            ? qsTr("10 minutes")
                            : Backend.bluetoothDiscoverableTimeout > 0
                              ? qsTr("%1 seconds").arg(
                                    Backend.bluetoothDiscoverableTimeout)
                              : qsTr("Unknown")
                onPicked: v => {
                    if (rw.key === "sleepLid")
                        Backend.setSleepPolicy("lid", v)
                    else if (rw.key === "sleepLidExternal")
                        Backend.setSleepPolicy("lidExternal", v)
                    else if (rw.key === "sleepPowerKey")
                        Backend.setSleepPolicy("powerKey", v)
                    else if (rw.key === "governor")
                        Backend.setCpuGovernor(v)
                    else if (rw.key === "wakeDays")
                        Backend.setWakeScheduleDays(v)
                    else if (rw.key === "wakeTime")
                        Backend.setWakeScheduleTime(v)
                    else if (rw.key === "powerAction")
                        Backend.setPowerScheduleAction(v)
                    else if (rw.key === "powerTime")
                        Backend.setPowerScheduleTime(v)
                    else if (rw.key === "privateAddr")
                        Backend.setPrivateWifiAddress(v)
                    else if (rw.key === "wakeOnLan")
                        Backend.setWakeOnLan(v)
                    else if (rw.key === "askJoin")
                        Backend.setAskToJoinNetworks(v)
                    else if (rw.key === "askHotspots")
                        Backend.setAskToJoinHotspots(v)
                    else if (rw.key === "hotspotBand")
                        Backend.setHotspotBand(v)
                    else if (rw.key === "hotspotShareFrom")
                        Backend.setHotspotShareFrom(v)
                    else if (rw.key === "serviceOrder")
                        Backend.setServiceOrder(v)
                    else if (rw.key === "ipv4Method")
                        Backend.setIpv4Method(v)
                    else if (rw.key === "ipv6Method")
                        Backend.setIpv6Method(v)
                    else if (rw.key === "mtu")
                        Backend.setMtu(v)
                    else if (rw.key === "dnsOverTls")
                        Backend.setDnsOverTls(v)
                    else if (rw.key === "ipv6Privacy")
                        Backend.setIpv6Privacy(v)
                    else if (rw.key === "autoPriority")
                        Backend.setAutoConnectPriority(v)
                    else if (rw.key === "reconnectRetries")
                        Backend.setReconnectRetries(v)
                    else if (rw.key === "wifiBand")
                        Backend.setWifiBand(v)
                    else if (rw.key === "wifiPowersave")
                        Backend.setWifiPowersave(v)
                    else if (rw.key === "ipv6AddrGen")
                        Backend.setIpv6AddrGen(v)
                    else if (rw.key === "dhcpTimeout")
                        Backend.setDhcpTimeout(v)
                    else if (rw.key === "authRetries")
                        Backend.setAuthRetries(v)
                    else if (rw.key === "btAudioProfile")
                        Backend.setBluetoothAudioProfile(
                            root.btDeviceAddress, v)
                    else if (rw.key === "btNoise")
                        Backend.setBtNoiseControl(v)
                    else if (rw.key === "btMicChannel")
                        Backend.setBtMicChannel(v)
                    else if (rw.key === "netProfile")
                        Backend.setNetworkProfile(v)
                    else if (rw.key === "dot1xAuth")
                        Backend.setDot1xAuth(v)
                    else if (rw.key === "proxyMode")
                        Backend.setProxyMode(v)
                    else if (rw.key === "powerProfile") {
                        var id = v === qsTr("Power Saver")
                            ? "power-saver"
                            : v === qsTr("Balanced") ? "balanced"
                            : v === qsTr("Performance")
                              ? "performance" : v
                        Backend.setPowerProfile(id)
                    } else if (rw.key === "btTimeout") {
                        Backend.setBluetoothDiscoverableTimeout(
                            v === qsTr("Always") ? 0
                            : v === qsTr("1 minute") ? 60
                            : v === qsTr("5 minutes") ? 300 : 600)
                    } } }
                     } }
            Loader { active: rw.kind === "slider"
                     sourceComponent: Component {
            GlassSlider { visible: rw.kind === "slider"
                width: Math.min(150, rw.width * 0.45)
                label: rw.label
                percentMode: "range"; defaultValue: rw.def
                from: 0; to: 1
                property real val: { var rev = root.prefRev
                    return rw.kind === "slider"
                    ? Backend.prefGet("glass-settings-team1", rw.key, rw.def) : 0 }
                Component.onCompleted: value = val
                onValChanged: value = val
                onMoved: v => {
                    Backend.prefSet("glass-settings-team1", rw.key, v)
                    root.prefRev++ } }
                     } }
            Loader { active: rw.kind === "realSlider"
                     sourceComponent: Component {
            GlassSlider { visible: rw.kind === "realSlider"
                width: Math.min(150, rw.width * 0.45)
                label: rw.label
                percentMode: "range"
                from: 0; to: 1
                property real shown: rw.key === "soundOut"
                    ? Math.max(0, Backend.outputVolume)
                    : rw.key === "chargeLimit" ? Backend.chargeLimit
                    : rw.key === "soundIn" ? Math.max(0, Backend.inputVolume) : 0
                Component.onCompleted: value = shown
                onShownChanged: value = shown
                onMoved: v => { if (rw.key === "soundOut")
                                    Backend.setOutputVolume(v)
                                else if (rw.key === "chargeLimit")
                                    Backend.setChargeLimit(v)
                                else if (rw.key === "soundIn") Backend.setInputVolume(v) } }
                     } }
            Loader { active: rw.kind === "check"
                     sourceComponent: Component {
            Rectangle { visible: rw.kind === "check"
                activeFocusOnTab: visible
                Keys.onSpacePressed: (event) => { if (!event.isAutoRepeat) checkArea.clicked(null) }
                Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat) checkArea.clicked(null) }
                Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat) checkArea.clicked(null) }
                Accessible.role: Accessible.CheckBox
                Accessible.name: rw.label
                Accessible.checkable: true
                Accessible.checked: val
                Accessible.onPressAction: checkArea.clicked(null)
                width: 20; height: 20; radius: 6
                anchors.verticalCenter: parent.verticalCenter
                property bool val: { var rev = root.prefRev
                    return rw.kind === "check"
                    ? Backend.prefGet("glass-settings-team1", rw.key, rw.def) : false }
                color: val ? (checkArea.pressed ? Theme.selection : Theme.accent)
                       : checkArea.pressed ? Theme.selection
                       : checkArea.containsMouse || activeFocus
                         ? Theme.hover : "transparent"
                border.color: activeFocus || val ? Theme.focusRing
                                                 : Theme.hairline
                border.width: activeFocus ? Theme.focusRingWidth : 1
                Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                GlassIcon { anchors.centerIn: parent; name: "check"
                    width: 12; height: 12; color: Theme.accentInk
                    visible: parent.val }
                MouseArea { id: checkArea; anchors.fill: parent
                    hoverEnabled: true; cursorShape: Qt.ArrowCursor
                    onClicked: {
                        Backend.prefSet("glass-settings-team1", rw.key, !parent.val)
                        root.prefRev++ } } }
                     } }
            Loader { active: rw.kind === "realText"
                     sourceComponent: Component {
            Rectangle { visible: rw.kind === "realText"
                width: Math.min(230, rw.width * 0.45); height: 30; radius: 15
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.capsule; border.width: 1
                border.color: realTextInput.activeFocus
                              ? Theme.focusRing : Theme.hairline
                TextInput { id: realTextInput
                    anchors.fill: parent
                    anchors.leftMargin: 12; anchors.rightMargin: 12
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize; clip: true
                    maximumLength: 63
                    selectByMouse: true
                    Accessible.role: Accessible.EditableText
                    Accessible.name: rw.label
                    Keys.onEscapePressed: { text = val; focus = false }
                    property string val: rw.kind !== "realText" ? ""
                        : rw.key === "btDevName"
                          ? (Backend.bluetoothDeviceDetails.name || "")
                        : rw.key === "btAlias"
                          ? Backend.bluetoothAlias
                          : rw.key === "hostname" ? Backend.hostName : ""
                    onValChanged: if (!activeFocus) text = val
                    Component.onCompleted: text = val
                    onEditingFinished: {
                        var v = text.trim()
                        if (v.length === 0 || v === val) { text = val; return }
                        if (rw.key === "btDevName")
                            Backend.renameBluetoothDevice(
                                root.btDeviceAddress, v)
                        else if (rw.key === "btAlias")
                            Backend.setBluetoothAlias(v)
                        else if (rw.key === "hostname") Backend.setHostName(v)
                        text = val } } }
                     } }
            Loader { active: rw.kind === "realCheck"
                     sourceComponent: Component {
            Rectangle { visible: rw.kind === "realCheck"
                activeFocusOnTab: visible
                Keys.onSpacePressed: (event) => { if (!event.isAutoRepeat) realCheckArea.clicked(null) }
                Keys.onReturnPressed: (event) => { if (!event.isAutoRepeat) realCheckArea.clicked(null) }
                Keys.onEnterPressed: (event) => { if (!event.isAutoRepeat) realCheckArea.clicked(null) }
                Accessible.role: Accessible.CheckBox
                Accessible.name: rw.label
                Accessible.checkable: true
                Accessible.checked: val
                Accessible.onPressAction: realCheckArea.clicked(null)
                width: 20; height: 20; radius: 6
                anchors.verticalCenter: parent.verticalCenter
                // Polkit rules file state, re-read by the backend
                // after every write — never a saved preference.
                readonly property string adminKey:
                    rw.key === "wifiAdminCreate" ? "create"
                    : rw.key === "wifiAdminChange" ? "change"
                    : rw.key === "wifiAdminToggle" ? "toggle" : ""
                property bool val: rw.kind === "realCheck" && adminKey.length > 0
                    && Backend.wifiAdminChecks[adminKey] === true
                color: val ? (realCheckArea.pressed ? Theme.selection : Theme.accent)
                       : realCheckArea.pressed ? Theme.selection
                       : realCheckArea.containsMouse || activeFocus
                         ? Theme.hover : "transparent"
                border.color: activeFocus || val ? Theme.focusRing
                                                 : Theme.hairline
                border.width: activeFocus ? Theme.focusRingWidth : 1
                Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                GlassIcon { anchors.centerIn: parent; name: "check"
                    width: 12; height: 12; color: Theme.accentInk
                    visible: parent.val }
                MouseArea { id: realCheckArea; anchors.fill: parent
                    hoverEnabled: true; cursorShape: Qt.ArrowCursor
                    onClicked: if (parent.adminKey.length > 0) Backend.setWifiAdminCheck(
                        parent.adminKey, !parent.val) } }
                     } }
            Loader { active: rw.kind === "info"
                     sourceComponent: Component {
            Rectangle { visible: rw.kind === "info"
                                 && rw.def === "Backend pending"
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: pendText.implicitWidth + 18
                implicitHeight: 22; radius: 11; color: Theme.capsule
                border.color: Theme.hairline; border.width: 1
                Text { textFormat: Text.PlainText; id: pendText; anchors.centerIn: parent
                       text: qsTr("Backend pending"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       font.weight: Font.DemiBold } }
                     } }
            Loader { active: rw.kind === "realInfo" || rw.kind === "info"
                     sourceComponent: Component {
            Text { textFormat: Text.PlainText; visible: rw.kind === "realInfo"
                            || (rw.kind === "info"
                                && rw.def !== "Backend pending")
                anchors.verticalCenter: parent.verticalCenter
                text: rw.kind === "realInfo" ? rw.realValue(rw.key)
                    : (typeof rw.def === "string" ? rw.def : "")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.fontSize
                width: Math.min(implicitWidth, 280, rw.width * 0.45)
                elide: Text.ElideMiddle
                horizontalAlignment: rw.rtl ? Text.AlignLeft : Text.AlignRight }
                     } }
            Loader { active: !rw.knownKind
                     sourceComponent: Component {
            Text { textFormat: Text.PlainText; text: qsTr("Unknown")
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.fontSize } } }
            Loader { active: rw.kind === "nav" || rw.kind === "action"
                     sourceComponent: Component {
            GlassIcon { visible: rw.kind === "nav"
                                 || rw.kind === "action"
                anchors.verticalCenter: parent.verticalCenter
                name: rw.rtl ? "chevron-left" : "chevron-right"
                width: 13; height: 13
                color: Theme.muted
                // Translate, not x: the Row owns x positioning.
                transform: Translate {
                    x: rwArea.containsMouse && !Theme.reduceMotion
                       ? (rw.rtl ? -2 : 2) : 0
                    Behavior on x { NumberAnimation {
                        duration: Theme.reduceMotion ? 0
                                              : Theme.fadeMs
                        easing.type: Easing.OutCubic } } } } } } }
        Rectangle { visible: !rw.last; anchors.bottom: parent.bottom
            anchors.left: parent.left; anchors.leftMargin: 14
            anchors.right: parent.right; height: 1; color: Theme.separator }
        MouseArea { id: rwArea; anchors.fill: parent
            enabled: rw.kind === "nav" || rw.kind === "action"
            hoverEnabled: enabled
            cursorShape: Qt.ArrowCursor
            onClicked: rw.activateNav() }
        Accessible.role: rw.navRow ? Accessible.Button
                                   : Accessible.ListItem
        Accessible.name: rw.kind === "realInfo"
            ? rw.label + ", " + rw.realValue(rw.key)
            : rw.kind === "info" && typeof rw.def === "string"
              && rw.def.length > 0 ? rw.label + ", " + rw.def
                                    : rw.label
        Accessible.description: rw.detail
        Accessible.ignored: !rw.navRow && rw.kind !== "info"
            && rw.kind !== "realInfo" && rw.knownKind
        Accessible.onPressAction: if (rw.navRow) rw.activateNav()
    }

    component T1Section: Column {
        id: sec
        property string title: ""
        property var rows: []
        property string ctx: ""
        // Surface behind the card, for the corner cutouts that
        // keep row hover/pressed fill inside the card radius
        // (batch507 F2). Panes sit on contentSurface; the
        // Connect sheet passes Theme.panelColor.
        property color surfaceColor: Theme.contentSurface
        signal navClicked(string title, string target)
        width: parent ? parent.width : 520
        spacing: Theme.sectionHeaderGap
        Text { textFormat: Text.PlainText; visible: sec.title.length > 0
               // split/join: replace() substitutes only the
               // first {app} and expands $-patterns in ctx
               // (batch507 F3).
               text: sec.title.split("{app}").join(sec.ctx)
               color: sec.enabled ? Theme.text : Theme.disabledText
               font.family: Theme.font
               font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold
               width: parent.width
               leftPadding: LayoutMirroring.enabled ? 14 : 2
               rightPadding: LayoutMirroring.enabled ? 2 : 14
               horizontalAlignment: LayoutMirroring.enabled
                   ? Text.AlignRight : Text.AlignLeft
               elide: LayoutMirroring.enabled ? Text.ElideLeft
                                              : Text.ElideRight
               Accessible.role: Accessible.Heading
               Accessible.name: text }
        Rectangle { width: parent.width; radius: 12
            color: sec.enabled ? Theme.grouped
                : Qt.rgba(Theme.grouped.r, Theme.grouped.g,
                          Theme.grouped.b, Theme.grouped.a * 0.5)
            border.color: sec.enabled ? Theme.separator
                                      : Theme.disabledGlyph
            border.width: 1
            implicitHeight: secCol.implicitHeight
            Accessible.ignored: true
            Column { id: secCol; width: parent.width
                Repeater { model: sec.rows
                    delegate: T1Row { id: r
                        required property var modelData
                        required property int index
                        row: r.modelData; ctx: sec.ctx
                        last: r.index === sec.rows.length - 1
                        onNavClicked: (t, tg) => sec.navClicked(t, tg) } } }
            // Corner cutouts + border overlay (batch507 F2): row
            // hover/pressed fill (radius Theme.radiusRow) poked
            // past the card's radius-12 corners and painted over
            // the hairline border. Cutouts repaint the surface
            // outside each corner arc; the overlay redraws the
            // border above the rows. No shader mask: MultiEffect
            // renders nothing under the software RHI backend
            // (GlassIcon.qml).
            Repeater { model: 4
                delegate: Shape {
                    required property int index
                    readonly property bool isRight: index % 2 === 1
                    readonly property bool isBottom: index >= 2
                    width: 12; height: 12; z: 2
                    x: isRight ? parent.width - width : 0
                    y: isBottom ? parent.height - height : 0
                    Accessible.ignored: true
                    ShapePath {
                        fillColor: sec.surfaceColor
                        strokeWidth: 0; strokeColor: "transparent"
                        startX: isRight ? 12 : 0
                        startY: isBottom ? 12 : 0
                        PathLine { x: isRight ? 0 : 12
                                   y: isBottom ? 12 : 0 }
                        PathArc { x: isRight ? 12 : 0
                                  y: isBottom ? 0 : 12
                                  radiusX: 12; radiusY: 12
                                  direction: (isRight === isBottom)
                                      ? PathArc.Counterclockwise
                                      : PathArc.Clockwise }
                        PathLine { x: isRight ? 12 : 0
                                   y: isBottom ? 12 : 0 } } } }
            Rectangle { anchors.fill: parent; radius: 12; z: 3
                color: "transparent"
                border.color: sec.enabled ? Theme.separator
                                          : Theme.disabledGlyph
                border.width: 1
                Accessible.ignored: true } }
    }

    Column { id: col
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 20; anchors.rightMargin: 20
        opacity: root.fade
        y: 10; spacing: 22
        transform: Translate { x: root.slide }
        // Subpage title (mac grammar: no in-content back button;
        // top chevron / sidebar re-click pop the subpage)
        Row { visible: root.sub.length > 0; spacing: 10
            Text { textFormat: Text.PlainText; text: root.subTitle; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.title3
                   font.weight: Font.DemiBold
                   anchors.verticalCenter: parent.verticalCenter } }
        // Batch1027 F2 honest labelling: secondary interface page.
        Text { textFormat: Text.PlainText; visible: root.sub === "net-iface" && !root.ifaceIsPrimary
               width: parent.width; wrapMode: Text.WordWrap
               leftPadding: 14; rightPadding: 14
               text: qsTr("The rows below show the primary connection (%1 on %2), not %3, so they are disabled here. Open %2 to change or delete that service.")
                   .arg(root.mapVal(Backend.networkInfo, "connection") || qsTr("unknown"))
                   .arg(root.mapVal(Backend.networkInfo, "device") || qsTr("unknown"))
                   .arg(root.selectedIface)
               color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.subhead }
        // Hero control card (video 19:03): description + toggle
        // top-right in the FIRST card; status dot underneath.
        // Other panes get no hero — header title appears once.
        Rectangle { visible: root.sub.length === 0
                             && (root.pane === "Wi-Fi"
                                 || root.pane === "Bluetooth")
            width: parent.width; radius: 12; color: Theme.grouped
            border.color: Theme.separator; border.width: 1
            implicitHeight: heroCol.implicitHeight + 28
            Column { id: heroCol
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: 14; anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10
                Item { width: parent.width
                       implicitHeight: heroText.implicitHeight
                    PaneIcon { pane: root.pane; chipSize: 38
                        windowActive: root.Window.window
                                      ? root.Window.window.active : true
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter }
                    Column { id: heroText
                        anchors.left: parent.left
                        anchors.leftMargin: 50
                        anchors.right: heroToggle.left
                        anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        Text { textFormat: Text.PlainText; text: root.pane; color: Theme.text
                               width: parent.width
                               elide: Text.ElideRight
                               font.family: Theme.font
                               font.pixelSize: Theme.title3
                               font.weight: Font.DemiBold }
                        Text { textFormat: Text.PlainText; width: parent.width
                               wrapMode: Text.WordWrap
                               text: root.pane === "Wi-Fi"
                                   ? qsTr("Set up Wi-Fi to wirelessly connect this computer to the internet. Turn on Wi-Fi, then choose a network to join.")
                                   : qsTr("Connect to accessories you can use for streaming music, typing, and gaming.")
                               color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.callout } }
                    GlassToggle { id: heroToggle
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        label: root.pane
                        on: root.pane === "Wi-Fi"
                            ? Backend.wifiEnabled
                            : Backend.bluetoothPowered
                        enabled: root.pane === "Wi-Fi"
                            ? Backend.wifiStateKnown && !Backend.wifiBusy
                            : Backend.bluetoothPowerKnown
                              && !Backend.bluetoothBusy
                        onToggled: v => {
                            if (root.pane === "Wi-Fi")
                                Backend.setWifiEnabled(v)
                            else Backend.setBluetoothPowered(v) } } }
                Row { spacing: 8
                    Rectangle { width: 9; height: 9; radius: 4.5
                        anchors.verticalCenter: parent.verticalCenter
                        color: (root.pane === "Wi-Fi"
                                    ? Backend.wifiEnabled
                                    : Backend.bluetoothPowered)
                               ? "#30d158" : Theme.danger }
                    Text { textFormat: Text.PlainText; text: root.pane === "Wi-Fi"
                               ? (!Backend.wifiStateKnown
                                  ? qsTr("Wi-Fi is unavailable")
                                  : Backend.wifiEnabled
                                    ? qsTr("Wi-Fi is on")
                                    : qsTr("Wi-Fi is off"))
                               : (!Backend.bluetoothPowerKnown
                                  ? qsTr("Bluetooth is unavailable")
                                  : Backend.bluetoothPowered
                                    ? qsTr("Bluetooth is on")
                                    : qsTr("Bluetooth is off"))
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           anchors.verticalCenter: parent.verticalCenter }
} } }

        // Live Wi-Fi networks (nmcli via Backend)
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Wi-Fi" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Wi-Fi" && root.sub.length === 0
                 width: parent.width; spacing: 6
            id: wifiLive
            Text { textFormat: Text.PlainText; text: qsTr("Nearby Networks"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: wifiCol.implicitHeight
                Column { id: wifiCol; width: parent.width
                    Text { textFormat: Text.PlainText; visible: Backend.wifiNetworks.length === 0
                        width: parent.width; leftPadding: 14
                        rightPadding: 14; wrapMode: Text.WordWrap
                        topPadding: 14; bottomPadding: 14
                        text: !Backend.wifiStateKnown
                            ? qsTr("Wi-Fi is unavailable.")
                            : Backend.wifiEnabled
                              ? qsTr("No networks found.")
                              : qsTr("Wi-Fi is off.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Repeater { model: Backend.wifiNetworks
                        delegate: Column { id: net
                            required property var modelData
                            required property int index
                            width: parent ? parent.width : 520
                            Item { width: parent.width; implicitHeight: 48
                                Column { anchors.left: parent.left
                                    anchors.leftMargin: 14
                                    anchors.right: netBtns.left
                                    anchors.rightMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 1
                                    // SSID is radio-untrusted
                                    // (batch706): PlainText.
                                    Text { textFormat: Text.PlainText; width: parent.width
                                        elide: Text.ElideRight
                                        text: net.modelData.ssid.length > 0
                                            ? net.modelData.ssid
                                            : qsTr("(hidden network)")
                                        color: Theme.text
                                        font.family: Theme.font
                                        font.pixelSize: Theme.fontSize
                                        font.weight: net.modelData.inUse
                                            ? Font.DemiBold : Font.Normal }
                                    Text { textFormat: Text.PlainText; width: parent.width
                                        elide: Text.ElideRight
                                        text: qsTr("Signal %1%").arg(net.modelData.signal)
                                            + (net.modelData.secured
                                               ? " · " + net.modelData.security
                                               : " · " + qsTr("Open"))
                                            + (net.modelData.inUse
                                               ? " · " + qsTr("Connected") : "")
                                        color: Theme.muted
                                        font.family: Theme.font
                                        font.pixelSize: Theme.subhead } }
                                Row { id: netBtns; spacing: 8
                                    anchors.right: parent.right
                                    anchors.rightMargin: 14
                                    anchors.verticalCenter: parent.verticalCenter
                                    GlassIcon { visible: net.modelData.inUse
                                        name: "check"; width: 15; height: 15
                                        color: Theme.accentText
                                        anchors.verticalCenter: parent.verticalCenter }
                                    GlassIcon { visible: net.modelData.secured
                                        name: "lock"; width: 14; height: 14
                                        color: Theme.muted
                                        anchors.verticalCenter: parent.verticalCenter }
                                    GlassIcon { name: "wifi"; width: 16; height: 16
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: net.modelData.signal >= 60
                                            ? Theme.text
                                            : net.modelData.signal >= 35
                                              ? Theme.muted : Theme.dangerText }
                                    GlassButton {
                                        visible: net.modelData.ssid.length > 0
                                        accessibleName: qsTr("%1 %2")
                                            .arg(net.modelData.inUse ? qsTr("Disconnect from") : qsTr("Join"))
                                            .arg(net.modelData.ssid)
                                        label: net.modelData.inUse
                                            ? qsTr("Disconnect") : qsTr("Join…")
                                        enabled: !Backend.wifiBusy
                                        onClicked: {
                                            if (net.modelData.inUse)
                                                Backend.disconnectWifi()
                                            else {
                                                root.joinSsid =
                                                    net.modelData.ssid
                                                root.joinSecured =
                                                    net.modelData.secured
                                                joinSheet.open() } } }
                                    GlassButton { label: qsTr("Details…")
                                        // F1: wifi-details acts on the
                                        // joined network only.
                                        visible: net.modelData.inUse
                                        accessibleName: qsTr("Details for %1").arg(net.modelData.ssid)
                                        onClicked: root.goSub(
                                            net.modelData.ssid.length > 0
                                                ? net.modelData.ssid
                                                : qsTr("Hidden network"),
                                            "wifi-details") } }
                                Rectangle { anchors.bottom: parent.bottom
                                    anchors.left: parent.left
                                    anchors.leftMargin: 14
                                    anchors.right: parent.right; height: 1
                                    color: Theme.separator
                                    visible: net.index < Backend.wifiNetworks.length - 1 } }
                            } } } }
            Row { spacing: 10
                GlassButton { label: qsTr("Connections…")
                              onClicked: Backend.openDeviceTool("nm-connection-editor") }
                GlassButton { label: qsTr("Rescan"); enabled: !Backend.wifiBusy
                              onClicked: Backend.refreshWifi(true) }
                GlassButton { label: qsTr("Advanced…")
                              onClicked: root.openSheetSub(
                                  "wifi-advanced", qsTr("Advanced")) } }
            BackendError { message: Backend.wifiError } }
                 } }
        // Join other network: real join by name
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "join-other"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "join-other"
                 width: parent.width; spacing: 10
            function joinOther() { otherJoin.clicked() }
            Flow { width: parent.width; spacing: 8
                Rectangle { width: Math.min(240, parent.width); height: 32; radius: 16
                    color: Theme.capsule; border.width: 1
                    border.color: ssidInput.activeFocus ? Theme.focusRing
                                                         : Theme.hairline
                    TextInput { id: ssidInput; anchors.fill: parent
                        anchors.leftMargin: 10; anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter; clip: true
                        Accessible.name: qsTr("Network name")
                        onAccepted: joinOther()
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Text { textFormat: Text.PlainText; visible: ssidInput.text.length === 0
                        anchors.left: parent.left; anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Network name"); color: Theme.muted
                        font.family: Theme.font; font.pixelSize: Theme.fontSize } }
                Rectangle { width: Math.min(200, parent.width); height: 32; radius: 16
                    color: Theme.capsule; border.width: 1
                    border.color: otherPw.activeFocus ? Theme.focusRing
                                                       : Theme.hairline
                    TextInput { id: otherPw; anchors.fill: parent
                        anchors.leftMargin: 10; anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter; clip: true
                        Accessible.name: qsTr("Password")
                        onAccepted: joinOther()
                        echoMode: TextInput.Password
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Text { textFormat: Text.PlainText; visible: otherPw.text.length === 0
                        anchors.left: parent.left; anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Password"); color: Theme.muted
                        font.family: Theme.font; font.pixelSize: Theme.fontSize } }
                GlassButton { id: otherJoin; label: qsTr("Join"); primary: true
                    enabled: !Backend.wifiBusy && ssidInput.text.length > 0
                    onClicked: {
                        Backend.connectWifiOptions(ssidInput.text,
                            otherPw.text,
                            Backend.prefGet("glass-settings-team1",
                                "join-other-security",
                                "WPA2/WPA3 Personal"),
                            Backend.prefGet("glass-settings-team1",
                                "join-other-remember-this-network",
                                true) === true,
                            Backend.prefGet("glass-settings-team1",
                                "join-other-hidden-network",
                                false) === true)
                        otherPw.text = "" } } }
            BackendError { message: Backend.wifiError } }
                 } }
        // Live Bluetooth devices (bluetoothctl via Backend)
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Bluetooth" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Bluetooth" && root.sub.length === 0
                 width: parent.width; spacing: 22
            Repeater { model: [
                    { title: qsTr("My Devices"), paired: true },
                    { title: qsTr("Nearby Devices"), paired: false } ]
                delegate: Column { id: btSec
                    required property var modelData
                    width: parent ? parent.width : 520; spacing: 6
                    readonly property var devices:
                        Array.from(Backend.bluetoothDevices)
                            .filter(d => d.paired === btSec.modelData.paired)
                    Text { textFormat: Text.PlainText; text: btSec.modelData.title; color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold; leftPadding: 14 }
                    Rectangle { width: parent.width; radius: 14
                        color: Theme.grouped; border.color: Theme.separator
                        border.width: 1; implicitHeight: btCol.implicitHeight
                        Column { id: btCol; width: parent.width
                            Text { textFormat: Text.PlainText; visible: btSec.devices.length === 0
                                width: parent.width; leftPadding: 14
                                rightPadding: 14; wrapMode: Text.WordWrap
                                topPadding: 14; bottomPadding: 14
                                text: btSec.modelData.paired
                                    ? qsTr("No Bluetooth Devices")
                                    : Backend.bluetoothPowered
                                      ? qsTr("No nearby devices. Scan to discover.")
                                      : qsTr("Bluetooth is off.")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.fontSize
                                horizontalAlignment: Text.AlignHCenter }
                            Repeater { model: btSec.devices
                                delegate: Item { id: dev
                                    required property var modelData
                                    required property int index
                                    width: parent ? parent.width : 520
                                    implicitHeight: 48
                                    Column { anchors.left: parent.left
                                        anchors.leftMargin: 14
                                        anchors.right: devBtns.left
                                        anchors.rightMargin: 12
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 1
                                        // BT name radio-untrusted
                                        // (batch706): PlainText.
                                        Text { width: parent.width
                                            textFormat: Text.PlainText
                                            elide: Text.ElideRight
                                            text: dev.modelData.name
                                            color: Theme.text
                                            font.family: Theme.font
                                            font.pixelSize: Theme.fontSize }
                                        Text { textFormat: Text.PlainText; width: parent.width
                                            elide: Text.ElideRight
                                            text: dev.modelData.address
                                                + (dev.modelData.connected
                                                   ? " · " + qsTr("Connected")
                                                   : dev.modelData.paired
                                                     ? " · " + qsTr("Paired")
                                                     : " · " + qsTr("Not paired"))
                                            color: Theme.muted
                                            font.family: Theme.font
                                            font.pixelSize: Theme.subhead } }
                                    Row { id: devBtns; spacing: 8
                                        anchors.right: parent.right
                                        anchors.rightMargin: 14
                                        anchors.verticalCenter: parent.verticalCenter
                                        GlassButton {
                                            visible: dev.modelData.connected
                                            label: qsTr("Disconnect")
                                            accessibleName: qsTr("Disconnect %1").arg(dev.modelData.name)
                                            enabled: !Backend.bluetoothBusy
                                            onClicked: Backend.bluetoothDeviceAction(
                                                "disconnect", dev.modelData.address) }
                                        GlassButton {
                                            visible: !dev.modelData.connected
                                                     && dev.modelData.paired
                                            label: qsTr("Connect")
                                            accessibleName: qsTr("Connect %1").arg(dev.modelData.name)
                                            enabled: !Backend.bluetoothBusy
                                            onClicked: Backend.bluetoothDeviceAction(
                                                "connect", dev.modelData.address) }
                                        GlassButton {
                                            visible: !dev.modelData.paired
                                            label: qsTr("Pair")
                                            accessibleName: qsTr("Pair %1").arg(dev.modelData.name)
                                            enabled: !Backend.bluetoothBusy
                                            onClicked: Backend.bluetoothDeviceAction(
                                                "pair", dev.modelData.address) }
                                        GlassButton {
                                            visible: dev.modelData.paired
                                            label: qsTr("Forget…")
                                            accessibleName: qsTr("Forget %1").arg(dev.modelData.name)
                                            enabled: !Backend.bluetoothBusy
                                            onClicked: {
                                                root.forgetName =
                                                    dev.modelData.name
                                                root.forgetAddress =
                                                    dev.modelData.address
                                                forgetDialog.open() } }
                                        GlassButton { label: qsTr("Details…")
                                            accessibleName: qsTr("Details for %1").arg(dev.modelData.name)
                                            onClicked: {
                                                root.btDeviceAddress =
                                                    dev.modelData.address
                                                root.btDeviceName =
                                                    dev.modelData.name
                                                root.goSub(
                                                    dev.modelData.name,
                                                    "bt-device") } } }
                                    Rectangle { anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 14
                                        anchors.right: parent.right; height: 1
                                        color: Theme.separator
                                        visible: dev.index < btSec.devices.length - 1 } } } } } } }
            Row { spacing: 10
                GlassButton { label: Backend.bluetoothBusy ? qsTr("Working…")
                                                           : qsTr("Scan")
                    enabled: !Backend.bluetoothBusy && Backend.bluetoothPowered
                    onClicked: Backend.scanBluetooth() }
                GlassButton { label: qsTr("Pair device…")
                    enabled: Backend.bluetoothPowered
                    onClicked: Backend.openDeviceTool("bluedevil-wizard") }
                GlassButton { label: qsTr("Advanced…")
                    onClicked: root.goSub(qsTr("Advanced"), "bt-advanced") } }
            BackendError { message: Backend.bluetoothError } }
                 } }
        // Live network interfaces
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Network" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Network" && root.sub.length === 0
                 width: parent.width; spacing: 6
            Text { textFormat: Text.PlainText; text: qsTr("Interfaces"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: ifaceCol.implicitHeight
                Column { id: ifaceCol; width: parent.width
                    Text { textFormat: Text.PlainText; visible: root.visibleInterfaces.length === 0
                        width: parent.width; leftPadding: 14
                        rightPadding: 14; topPadding: 14
                        bottomPadding: 14; wrapMode: Text.WordWrap
                        text: qsTr("No active interfaces. Turn on “Make inactive services visible” below to show the rest.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Repeater { model: root.visibleInterfaces
                        delegate: Item { id: iface
                            required property var modelData
                            required property int index
                            width: parent ? parent.width : 520
                            implicitHeight: 48
                            activeFocusOnTab: true
                            Keys.onSpacePressed: iface.activate()
                            Keys.onReturnPressed: iface.activate()
                            Keys.onEnterPressed: iface.activate()
                            function activate() {
                                root.selectedIface = iface.modelData.name
                                root.goSub(
                                iface.modelData.kind + " · "
                                    + iface.modelData.name,
                                "net-iface") }
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("%1, %2, %3")
                                .arg(iface.modelData.kind)
                                .arg(iface.modelData.name)
                                .arg(iface.modelData.state.length > 0
                                     ? iface.modelData.state
                                     : qsTr("unknown"))
                            Accessible.onPressAction: iface.activate()
                            Rectangle { z: -1; anchors.fill: parent
                                anchors.margins: 3
                                radius: Theme.radiusRow
                                color: ifaceArea.pressed
                                       ? Theme.selection
                                       : ifaceArea.containsMouse
                                       ? Theme.hover : "transparent"
                                border.width: iface.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } } }
                            Rectangle { width: 8; height: 8; radius: 4
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                color: iface.modelData.state === "up"
                                    ? "#34c759" : Theme.dangerFill }
                            Column { anchors.left: parent.left
                                anchors.leftMargin: 32
                                anchors.right: parent.right
                                anchors.rightMargin: 40
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text { textFormat: Text.PlainText; text: iface.modelData.kind
                                       width: parent.width
                                       elide: Text.ElideRight
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Text { textFormat: Text.PlainText; width: parent.width
                                       elide: Text.ElideRight
                                       text: iface.modelData.name + " · "
                                           + (iface.modelData.state.length > 0
                                              ? iface.modelData.state
                                              : qsTr("unknown"))
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.subhead } }
                            GlassIcon { name: "chevron-right"; width: 13
                                height: 13; color: Theme.muted
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter }
                            Rectangle { anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 32
                                anchors.right: parent.right; height: 1
                                color: Theme.separator
                                visible: iface.index
                                    < root.visibleInterfaces.length - 1 }
                            MouseArea { id: ifaceArea
                                anchors.fill: parent; hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: iface.activate() } } } } } }
                 } }

        // Known networks: saved NetworkManager profiles (nmcli via
        // Backend). Auto-join writes connection.autoconnect and is
        // confirmed by re-reading; Forget deletes the profile.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "wifi-known"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "wifi-known"
                 width: parent.width; spacing: 6
            Row { width: parent.width
                Text { textFormat: Text.PlainText; text: qsTr("Known Networks"); color: Theme.muted
                       width: parent.width - knownRefresh.width
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       font.weight: Font.DemiBold; leftPadding: 14
                       anchors.verticalCenter: parent.verticalCenter }
                GlassButton { id: knownRefresh
                    label: Backend.knownWifiBusy ? qsTr("Working…")
                                                 : qsTr("Refresh")
                    enabled: !Backend.knownWifiBusy
                    onClicked: Backend.refreshKnownWifi() } }
            Rectangle { width: parent.width; radius: 12; color: Theme.grouped
                border.color: Theme.separator; border.width: 1
                implicitHeight: knownCol.implicitHeight
                Column { id: knownCol; width: parent.width
                    Text { textFormat: Text.PlainText; visible: Backend.knownWifiNetworks.length === 0
                        width: parent.width; leftPadding: 14
                        rightPadding: 14; topPadding: 14; bottomPadding: 14
                        wrapMode: Text.WordWrap
                        text: Backend.knownWifiBusy
                            ? qsTr("Reading saved networks…")
                            : Backend.knownWifiError.length > 0
                              ? qsTr("Saved networks could not be read — see the error below.")
                              : qsTr("No saved Wi-Fi networks. Networks you join will appear here.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Repeater { model: Backend.knownWifiNetworks
                        delegate: Item { id: known
                            required property var modelData
                            required property int index
                            width: parent ? parent.width : 520
                            implicitHeight: 52
                            Column { anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: knownBtns.left
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                // Saved SSID/profile name
                                // untrusted (batch706): PlainText.
                                Text { width: parent.width
                                       textFormat: Text.PlainText
                                       elide: Text.ElideRight
                                       text: known.modelData.ssid.length > 0
                                           ? known.modelData.ssid
                                           : known.modelData.name
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: known.modelData.active
                                           ? Font.DemiBold : Font.Normal }
                                Text { width: parent.width
                                       textFormat: Text.PlainText
                                       elide: Text.ElideRight
                                       text: (known.modelData.active
                                              ? qsTr("Connected")
                                              : qsTr("Saved"))
                                           + " · " + (known.modelData.autoconnect
                                               ? qsTr("Auto-join on")
                                               : qsTr("Auto-join off"))
                                           + (known.modelData.ssid.length > 0
                                              && known.modelData.ssid
                                                 !== known.modelData.name
                                              ? " · " + qsTr("Profile “%1”")
                                                    .arg(known.modelData.name)
                                              : "")
                                           + (known.modelData.device.length > 0
                                              ? " · " + known.modelData.device
                                              : "")
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead } }
                            Row { id: knownBtns; spacing: 8
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                Text { textFormat: Text.PlainText; text: qsTr("Auto-join")
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead
                                       anchors.verticalCenter: parent.verticalCenter }
                                GlassToggle {
                                    on: known.modelData.autoconnect
                                    enabled: !Backend.knownWifiBusy
                                    label: qsTr("Auto-join %1")
                                        .arg(known.modelData.name)
                                    anchors.verticalCenter: parent.verticalCenter
                                    onToggled: v =>
                                        Backend.setKnownWifiAutoJoin(
                                            known.modelData.uuid, v) }
                                GlassButton {
                                    label: qsTr("Copy password")
                                    accessibleName: qsTr("Copy password for %1").arg(known.modelData.ssid.length > 0 ? known.modelData.ssid : known.modelData.name)
                                    enabled: !Backend.knownWifiBusy
                                    anchors.verticalCenter: parent.verticalCenter
                                    onClicked: Backend.copyKnownWifiPassword(
                                        known.modelData.uuid,
                                        known.modelData.ssid.length > 0
                                            ? known.modelData.ssid
                                            : known.modelData.name) }
                                GlassButton { label: qsTr("Forget…")
                                    accessibleName: qsTr("Forget %1").arg(known.modelData.ssid.length > 0 ? known.modelData.ssid : known.modelData.name)
                                    enabled: !Backend.knownWifiBusy
                                    anchors.verticalCenter: parent.verticalCenter
                                    onClicked: {
                                        root.forgetWifiName =
                                            known.modelData.ssid.length > 0
                                            ? known.modelData.ssid
                                            : known.modelData.name
                                        root.forgetWifiUuid =
                                            known.modelData.uuid
                                        wifiForgetDialog.open() } } }
                            Rectangle { anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right; height: 1
                                color: Theme.separator
                                visible: known.index
                                    < Backend.knownWifiNetworks.length - 1 } } } } }
            Text { textFormat: Text.PlainText; visible: Backend.knownWifiPasswordStatus.length > 0
                   width: parent.width; leftPadding: 14
                   rightPadding: 14; wrapMode: Text.WordWrap
                   text: Backend.knownWifiPasswordStatus
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead }
            BackendError { message: Backend.knownWifiError } }
                 } }
        // Energy: profile/battery/sleep errors + refresh (real reads)
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Energy" && root.sub.length === 0
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Energy" && root.sub.length === 0
                 width: parent.width; spacing: 10
            BackendError { messages: [Backend.powerError,
                                      Backend.wiredError,
                                      Backend.networkError] }
            GlassButton { label: Backend.powerBusy ? qsTr("Working…")
                                                   : qsTr("Refresh")
                          enabled: !Backend.powerBusy
                          onClicked: Backend.refreshPower() } }
                 } }
        // Bluetooth device: trust is a real BlueZ verb, verified by
        // re-reading the device; errors stay verbatim.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "bt-device"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "bt-device"
                 width: parent.width; spacing: 10
            Row { spacing: 10
                GlassButton {
                    label: { var d = Backend.bluetoothDeviceDetails
                             return d.trusted ? qsTr("Untrust")
                                              : qsTr("Trust") }
                    enabled: !Backend.bluetoothBusy
                        && root.btDeviceAddress.length > 0
                    onClicked: { var d = Backend.bluetoothDeviceDetails
                                 Backend.bluetoothDeviceAction(
                                     d.trusted ? "untrust" : "trust",
                                     root.btDeviceAddress) } }
                GlassButton { label: qsTr("Refresh")
                    enabled: !Backend.bluetoothBusy
                    onClicked: Backend.refreshBluetoothDevice(
                        root.btDeviceAddress) } }
            BackendError { message: Backend.bluetoothError } }
                 } }
        // Live VPN profiles (nmcli): connect/disconnect is confirmed
        // by re-reading the profile list.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: (root.pane === "VPN" && root.sub.length === 0) || root.sub === "vpn-main"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: (root.pane === "VPN" && root.sub.length === 0) || root.sub === "vpn-main"
                 width: parent.width; spacing: 6
            Text { textFormat: Text.PlainText; text: qsTr("Configurations"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold; leftPadding: 14 }
            Rectangle { width: parent.width; radius: 12
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1; implicitHeight: vpnCol.implicitHeight
                Column { id: vpnCol; width: parent.width
                    Text { textFormat: Text.PlainText; visible: Backend.vpnConnections.length === 0
                        width: parent.width; leftPadding: 14
                        topPadding: 14; bottomPadding: 14
                        text: qsTr("No VPN configurations. Import a WireGuard or OpenVPN profile with nmcli connection import and it will appear here.")
                        wrapMode: Text.WordWrap
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Repeater { model: Backend.vpnConnections
                        delegate: Item { id: vpn
                            required property var modelData
                            required property int index
                            width: parent ? parent.width : 520
                            implicitHeight: 48
                            Column { anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: vpnToggle.left
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text { textFormat: Text.PlainText; width: parent.width
                                    elide: Text.ElideRight
                                    text: vpn.modelData.name
                                    color: Theme.text
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSize
                                    font.weight: vpn.modelData.active
                                        ? Font.DemiBold : Font.Normal }
                                Text { textFormat: Text.PlainText; width: parent.width
                                    elide: Text.ElideRight
                                    text: vpn.modelData.type
                                        + (vpn.modelData.active
                                           ? " · " + qsTr("Connected")
                                           : " · " + qsTr("Not connected"))
                                    color: Theme.muted
                                    font.family: Theme.font
                                    font.pixelSize: Theme.subhead } }
                            GlassToggle { id: vpnToggle
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                on: vpn.modelData.active
                                enabled: !Backend.networkBusy
                                label: qsTr("Connect %1")
                                    .arg(vpn.modelData.name)
                                onToggled: v => Backend.setVpnActive(
                                    vpn.modelData.uuid, v) }
                            Rectangle { anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right; height: 1
                                color: Theme.separator
                                visible: vpn.index
                                    < Backend.vpnConnections.length - 1 } } } } }
            BackendError { message: Backend.networkError } }
                 } }
        // Network detail errors (addressing/metered/hotspot/SSH).
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Network" || (root.pane === "Wi-Fi" && root.sub.length === 0) || root.inList(root.sub, ["wifi-details", "wifi-advanced", "net-iface", "net-details", "dns", "hotspot", "sharing", "dot1x", "vpn-add"])
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Network"
                          || (root.pane === "Wi-Fi"
                              && root.sub.length === 0)
                          || root.inList(root.sub, ["wifi-details", "wifi-advanced", "net-iface", "net-details", "dns", "hotspot", "sharing", "dot1x", "vpn-add"])
                 width: parent.width; spacing: 6
            // On the Wi-Fi pane the same nmcli failure arrives
            // as both wifiError (shown above) and networkError:
            // one card, not the identical text twice.
            BackendError { messages: [
                Backend.networkError === Backend.wifiError
                    && root.pane === "Wi-Fi"
                    && root.sub.length === 0
                    ? "" : Backend.networkError,
                Backend.knownWifiError ] } }
                 } }
        // Firewall / Help failures, verbatim from the backend.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.pane === "Network" || root.sub === "firewall" || root.sub === "fw-apps" || (root.sub.length === 0 && root.inList(root.pane, ["Wi-Fi", "Bluetooth"]))
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.pane === "Network"
                          || root.sub === "firewall"
                          || root.sub === "fw-apps"
                          || (root.sub.length === 0
                              && root.inList(root.pane,
                                             ["Wi-Fi", "Bluetooth"]))
                 width: parent.width; spacing: 6
            BackendError { messages: [Backend.firewallError,
                                      Backend.helpError] } }
                 } }
        // Per-app firewall rules: listening apps (ss) crossed with
        // the firewalld default zone's open ports. Allow/Block
        // writes that port runtime + permanent, re-read confirmed.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "fw-apps"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "fw-apps"
                 width: parent.width; spacing: 6
            Row { width: parent.width
                Text { textFormat: Text.PlainText; text: qsTr("Listening Apps"); color: Theme.muted
                       width: parent.width - fwRefresh.width
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       font.weight: Font.DemiBold; leftPadding: 14
                       anchors.verticalCenter: parent.verticalCenter }
                GlassButton { id: fwRefresh
                    label: Backend.firewallBusy ? qsTr("Working…")
                                                : qsTr("Refresh")
                    enabled: !Backend.firewallBusy
                    onClicked: Backend.refreshFirewallApps() } }
            Rectangle { width: parent.width; radius: 12
                color: Theme.grouped; border.color: Theme.separator
                border.width: 1; implicitHeight: fwCol.implicitHeight
                Column { id: fwCol; width: parent.width
                    Text { textFormat: Text.PlainText; visible: Backend.firewallAppRules.length === 0
                        width: parent.width; leftPadding: 14
                        rightPadding: 14; topPadding: 14
                        bottomPadding: 14; wrapMode: Text.WordWrap
                        text: Backend.firewallBusy
                            ? qsTr("Reading listening apps and firewalld ports…")
                            : Backend.firewallError.length > 0
                              ? qsTr("Per-app rules could not be read — see the error below.")
                              : qsTr("No apps are listening for incoming connections.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Repeater { model: Backend.firewallAppRules
                        delegate: Item { id: fwApp
                            required property var modelData
                            required property int index
                            width: parent ? parent.width : 520
                            implicitHeight: 52
                            Column { anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: fwBtns.left
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text { textFormat: Text.PlainText; width: parent.width
                                       elide: Text.ElideRight
                                       text: fwApp.modelData.app
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Text { textFormat: Text.PlainText; width: parent.width
                                       elide: Text.ElideRight
                                       text: qsTr("Port %1/%2 · %3")
                                           .arg(fwApp.modelData.port)
                                           .arg(fwApp.modelData.proto)
                                           .arg(fwApp.modelData.allowed
                                               ? qsTr("Allowed")
                                               : qsTr("Blocked"))
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead } }
                            Row { id: fwBtns; spacing: 8
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                Text { textFormat: Text.PlainText; text: qsTr("Allow")
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead
                                       anchors.verticalCenter: parent.verticalCenter }
                                GlassToggle {
                                    on: fwApp.modelData.allowed
                                    enabled: !Backend.firewallBusy
                                    label: qsTr("Allow %1")
                                        .arg(fwApp.modelData.app)
                                    anchors.verticalCenter: parent.verticalCenter
                                    onToggled: v =>
                                        Backend.setFirewallAppAllowed(
                                            fwApp.modelData.port,
                                            fwApp.modelData.proto, v) } }
                            Rectangle { anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right; height: 1
                                color: Theme.separator
                                visible: fwApp.index
                                    < Backend.firewallAppRules.length - 1 } } } } }
            BackendError { message: Backend.firewallError } }
                 } }
        Repeater { model: root.sections
            delegate: T1Section { id: s
                enabled: !(root.sub === "net-iface" && !root.ifaceIsPrimary)
                required property var modelData
                title: s.modelData[0]; rows: s.modelData[1]
                ctx: root.subTitle
                onNavClicked: (t, tg) => root.goSub(t, tg) } }
        // Manual DNS editor: prefilled from the active profile's
        // ipv4.dns + ipv6.dns each time the subpage opens
        // (batch1065); Apply writes the
        // profile + reapplies the device (Backend.setDnsServers).
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "dns"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "dns"
                 width: parent.width; spacing: 10
            onVisibleChanged: if (visible) {
                dnsField.text = [root.mapVal(
                        Backend.networkInfo, "manualDns") || "",
                    root.mapVal(Backend.networkInfo,
                                "manualDns6") || ""]
                    .filter(function(x) { return x !== "" })
                    .join(", ")
                searchField.text = root.mapVal(
                    Backend.networkInfo, "manualSearchDomains")
                    || "" }
            ProxyField { id: dnsField; label: qsTr("DNS servers")
                placeholder: qsTr("1.1.1.1, 9.9.9.9")
                onAccepted: if (dnsApply.enabled) dnsApply.clicked() }
            Row { width: parent.width; spacing: 10
                GlassButton { id: dnsApply; label: qsTr("Apply")
                    primary: true; enabled: !Backend.networkBusy
                    onClicked: Backend.setDnsServers(dnsField.text) }
                GlassButton { label: qsTr("Use automatic")
                    enabled: !Backend.networkBusy
                    onClicked: { dnsField.text = ""
                                 Backend.setDnsServers("") } }
                Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(340, Math.max(160, parent.width - 230)); wrapMode: Text.WordWrap
                    text: qsTr("Manual servers replace the router's DNS on this connection only.")
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.subhead } }
            ProxyField { id: searchField
                label: qsTr("Search domains")
                placeholder: qsTr("example.com, home.lan")
                onAccepted: if (searchApply.enabled)
                                searchApply.clicked() }
            Row { width: parent.width; spacing: 10
                GlassButton { id: searchApply; label: qsTr("Apply")
                    primary: true; enabled: !Backend.networkBusy
                    onClicked: Backend.setDnsSearchDomains(
                        searchField.text) }
                GlassButton { label: qsTr("Use automatic")
                    enabled: !Backend.networkBusy
                    onClicked: { searchField.text = ""
                                 Backend.setDnsSearchDomains("") } }
                Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(340, Math.max(160, parent.width - 230)); wrapMode: Text.WordWrap
                    text: qsTr("Short hostnames are tried under these domains on this connection only.")
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.subhead } } }
                 } }
        // Proxies editor: fields prefill from kioslaverc each time
        // the subpage opens; Apply writes kioslaverc (KDE apps,
        // immediate) + environment.d (other apps, next sign-in)
        // and the rows above settle on the re-read values.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "proxy"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "proxy"
                 width: parent.width; spacing: 10
            onVisibleChanged: if (visible) {
                var p = Backend.proxySettings
                pxHttp.text = root.mapVal(p, "http")
                pxHttps.text = root.mapVal(p, "https")
                pxSocks.text = root.mapVal(p, "socks")
                pxPac.text = root.mapVal(p, "pacUrl")
                pxNoProxy.text = root.mapVal(p, "noProxy") }
            ProxyField { id: pxHttp; label: qsTr("HTTP proxy")
                placeholder: qsTr("proxy.example.com:8080")
                onAccepted: proxyApply.clicked() }
            ProxyField { id: pxHttps; label: qsTr("HTTPS proxy")
                placeholder: qsTr("proxy.example.com:8080")
                onAccepted: proxyApply.clicked() }
            ProxyField { id: pxSocks; label: qsTr("SOCKS proxy")
                placeholder: qsTr("proxy.example.com:1080")
                onAccepted: proxyApply.clicked() }
            ProxyField { id: pxPac
                label: qsTr("Configuration URL")
                placeholder: qsTr("https://example.com/proxy.pac")
                onAccepted: proxyApply.clicked() }
            ProxyField { id: pxNoProxy; label: qsTr("Bypass proxy for")
                placeholder: qsTr("localhost,127.0.0.1,.local")
                onAccepted: proxyApply.clicked() }
            Row { width: parent.width; spacing: 10
                GlassButton { id: proxyApply; label: qsTr("Apply")
                    primary: true
                    onClicked: Backend.applyProxy(pxHttp.text,
                        pxHttps.text, pxSocks.text, pxPac.text,
                        pxNoProxy.text) }
                Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(360, Math.max(160, parent.width - 130)); wrapMode: Text.WordWrap
                    text: qsTr("Servers are host:port; empty clears. Applying servers selects Manual mode, a URL alone selects Automatic.")
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.subhead } }
            BackendError { message: Backend.proxyError } }
                 } }
        // VPN create/import editor: type + authentication come
        // from the picker rows above; the profile is created or
        // imported through NetworkManager and confirmed in the
        // VPN list. WireGuard imports a .conf (keys included);
        // creating one from a server address is refused honestly.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "vpn-add"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "vpn-add"
                 width: parent.width; spacing: 10
            ProxyField { id: vpnName; label: qsTr("Display name")
                placeholder: qsTr("Work VPN")
                onAccepted: if (vpnCreate.enabled) vpnCreate.clicked() }
            ProxyField { id: vpnServer; label: qsTr("Server address")
                placeholder: qsTr("vpn.example.com")
                onAccepted: if (vpnCreate.enabled) vpnCreate.clicked() }
            ProxyField { id: vpnAccount; label: qsTr("Account name")
                placeholder: qsTr("you@example.com")
                onAccepted: if (vpnCreate.enabled) vpnCreate.clicked() }
            Row { spacing: 10
                GlassButton { id: vpnCreate; label: qsTr("Create")
                    primary: true
                    enabled: !Backend.networkBusy
                    onClicked: Backend.createVpn(
                        Backend.prefGet("glass-settings-team1",
                            "vpn-add-type", "WireGuard"),
                        vpnName.text, vpnServer.text,
                        vpnAccount.text,
                        Backend.prefGet("glass-settings-team1",
                            "vpn-add-authentication", "Password")) }
                Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                    width: 340; wrapMode: Text.WordWrap
                    text: qsTr("Created profiles do not auto-connect. Passwords are asked when you connect.")
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.subhead } }
            ProxyField { id: vpnFile
                label: qsTr("Import file")
                placeholder: qsTr("~/Downloads/wg0.conf")
                onAccepted: if (vpnImport.enabled) vpnImport.clicked() }
            Row { spacing: 10
                GlassButton { id: vpnImport
                    label: qsTr("Import configuration")
                    enabled: !Backend.networkBusy
                    onClicked: Backend.importVpn(
                        Backend.prefGet("glass-settings-team1",
                            "vpn-add-type", "WireGuard"),
                        vpnFile.text) }
                Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                    width: 340; wrapMode: Text.WordWrap
                    text: qsTr("WireGuard .conf or OpenVPN .ovpn, matching the Type above. Imported profiles do not auto-connect.")
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.subhead } } }
                 } }
        // 802.1X identity editor: prefilled from the joined
        // profile each time the subpage opens; Apply writes
        // 802-1x.identity + 802-1x.ca-cert and settles on re-read.
        // Lazy section (Dec 23 open-lag round 2): created
        // on first show, then kept; not at pane load.
        Loader { width: parent.width
                 visible: root.sub === "dot1x"
                 asynchronous: true
                 property bool keep: false
                 active: visible || keep
                 onLoaded: keep = true
                 sourceComponent: Component {
        Column { visible: root.sub === "dot1x"
                 width: parent.width; spacing: 10
            onVisibleChanged: if (visible) {
                dot1xUser.text = root.mapVal(Backend.networkInfo,
                                             "dot1xIdentity") || ""
                dot1xCert.text = root.mapVal(Backend.networkInfo,
                                             "dot1xCaCert") || "" }
            ProxyField { id: dot1xUser; label: qsTr("Username")
                placeholder: qsTr("you@example.com")
                onAccepted: if (dot1xApply.enabled)
                                dot1xApply.clicked() }
            ProxyField { id: dot1xCert
                label: qsTr("CA certificate")
                placeholder: qsTr("/etc/ssl/certs/ca.pem")
                onAccepted: if (dot1xApply.enabled)
                                dot1xApply.clicked() }
            Row { spacing: 10
                GlassButton { id: dot1xApply; label: qsTr("Apply")
                    primary: true; enabled: !Backend.networkBusy
                    onClicked: Backend.applyDot1xIdentity(
                        dot1xUser.text, dot1xCert.text) }
                Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                    width: 340; wrapMode: Text.WordWrap
                    text: qsTr("Empty fields clear the saved value. Applies to the joined Wi-Fi network; reconnect to use it.")
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.subhead } } }
                 } }
        Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.WordWrap
            text: qsTr("Rows marked “backend pending” save your choice and take effect when that backend lands. Nothing here fakes a result.")
            color: Theme.muted; font.family: Theme.font
            font.pixelSize: Theme.subhead; leftPadding: 14 }
    }
    // macOS join sheet: password is asked in an attached sheet,
    // never inline in the network list.
    // Sheet instead of subpage-push (Wi-Fi Advanced, Firewall
    // Options — video modal cards): same real rows, Done button.
    GlassSheet { id: genericSheet
        title: root.sheetTitle
        sheetWidth: 540; sheetHeight: 480
        Component.onCompleted: {
            genericSheet.parent = root.Window.contentItem
            genericSheet.anchors.fill = genericSheet.parent }
        Column { anchors.fill: parent; spacing: 12
            Flickable { width: parent.width
                        height: parent.height - 52; clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        flickableDirection: Flickable.VerticalFlick
                        pressDelay: 50
                        contentHeight: sheetCol.implicitHeight
                Column { id: sheetCol; width: parent.width; spacing: 14
                    Repeater { model: root.subpages[root.sheetSub] || []
                        delegate: T1Section { id: ss
                            required property var modelData
                            surfaceColor: Theme.panelColor
                            title: ss.modelData[0]
                            rows: ss.modelData[1]; ctx: root.sheetTitle
                            onNavClicked: (t, tg) => {
                                genericSheet.close()
                                root.goSub(t, tg) } } } } }
            Row { anchors.right: parent.right
                GlassButton { primary: true; label: qsTr("Done")
                              onClicked: genericSheet.close() } } } }
    GlassSheet { id: joinSheet
        // Batch1027 F7: stay open until the backend settles; a
        // wrong-password error must land in this sheet, not behind it.
        property bool joinPending: false
        property bool joinSawBusy: false
        onShownChanged: if (shown && root.joinSecured) joinPw.forceActiveFocus()
        Connections { target: Backend
            function onWifiChanged() {
                if (!joinSheet.joinPending) return
                if (Backend.wifiBusy) { joinSheet.joinSawBusy = true; return }
                if (!joinSheet.joinSawBusy) return
                joinSheet.joinPending = false; joinSheet.joinSawBusy = false
                if (Backend.wifiError.length === 0) {
                    joinPw.text = ""; joinSheet.close() }
                else joinPw.forceActiveFocus() } }
        title: qsTr("Join “%1”").arg(root.joinSsid)
        sheetWidth: 420; sheetHeight: 252
        Component.onCompleted: {
            joinSheet.parent = root.Window.contentItem
            joinSheet.anchors.fill = joinSheet.parent }
        Column { anchors.fill: parent; spacing: 14
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.WordWrap
                   text: root.joinSecured
                       ? qsTr("Enter the password for this network.")
                       : qsTr("This is an open network — no password needed.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout; lineHeight: 1.18 }
            Row { spacing: 12; visible: root.joinSecured
                Text { textFormat: Text.PlainText; text: qsTr("Password"); color: Theme.text
                       width: 86; horizontalAlignment: Text.AlignRight
                       anchors.verticalCenter: parent.verticalCenter
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize }
                Rectangle { width: 240; height: 30; radius: 15
                    color: Theme.capsule; border.width: 1
                    border.color: joinPw.activeFocus ? Theme.focusRing
                                                      : Theme.hairline
                    Behavior on border.color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    TextInput { id: joinPw; anchors.fill: parent
                        anchors.leftMargin: 12; anchors.rightMargin: 12
                        verticalAlignment: TextInput.AlignVCenter
                        clip: true; echoMode: TextInput.Password
                        activeFocusOnTab: true
                        Accessible.name: qsTr("Password for %1").arg(root.joinSsid)
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        onAccepted: if (joinConfirm.enabled) joinConfirm.clicked() } } }
            BackendError { message: Backend.wifiError
                           width: parent.width }
            Row { anchors.right: parent.right; spacing: 10
                GlassButton { label: qsTr("Cancel")
                              onClicked: { joinPw.text = ""
                                           joinSheet.joinPending = false
                                           joinSheet.close() } }
                GlassButton { id: joinConfirm; label: qsTr("Join")
                    primary: true
                    enabled: !Backend.wifiBusy && !joinSheet.joinPending
                             && (!root.joinSecured || joinPw.text.length > 0)
                    onClicked: {
                        joinSheet.joinPending = true
                        joinSheet.joinSawBusy = false
                        Backend.connectWifi(root.joinSsid, joinPw.text)
                        // Synchronous refusal (e.g. line break): no
                        // busy phase will follow; stay open on error.
                        if (!Backend.wifiBusy) {
                            joinSheet.joinPending = false
                            if (Backend.wifiError.length === 0) {
                                joinPw.text = ""; joinSheet.close() } } } } } } }
    // Destructive + live: confirm before forgetting a device.
    GlassDialog { id: forgetDialog; destructive: true
        title: qsTr("Forget “%1”?").arg(root.forgetName)
        message: qsTr("This computer will no longer pair with this device automatically. You can pair it again later.")
        confirmLabel: qsTr("Forget Device")
        Component.onCompleted: {
            forgetDialog.parent = root.Window.contentItem
            forgetDialog.anchors.fill = forgetDialog.parent }
        onConfirmed: Backend.bluetoothDeviceAction(
            "remove", root.forgetAddress) }
    // Destructive + live: confirm before deleting a saved profile.
    // Destructive + live: confirm before deleting the profile.
    GlassDialog { id: serviceDeleteDialog; destructive: true
        title: qsTr("Delete “%1”?").arg(
            root.mapVal(Backend.networkInfo, "connection") || "")
        message: qsTr("This saved NetworkManager profile is removed and the connection drops. You can add the service again later.")
        confirmLabel: qsTr("Delete Service")
        Component.onCompleted: {
            serviceDeleteDialog.parent = root.Window.contentItem
            serviceDeleteDialog.anchors.fill = serviceDeleteDialog.parent }
        onConfirmed: Backend.deletePrimaryService() }
    GlassDialog { id: wifiForgetDialog; destructive: true
        title: qsTr("Forget “%1”?").arg(root.forgetWifiName)
        message: qsTr("This computer will no longer join this network automatically, and its saved password is removed from this computer. You can join it again later.")
        confirmLabel: qsTr("Forget Network")
        Component.onCompleted: {
            wifiForgetDialog.parent = root.Window.contentItem
            wifiForgetDialog.anchors.fill = wifiForgetDialog.parent }
        onConfirmed: Backend.forgetKnownWifi(root.forgetWifiUuid) }
}
