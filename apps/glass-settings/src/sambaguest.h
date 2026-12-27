#pragma once
#include <QString>

// Security batch1071: "Allow guests to connect to shared
// folders" wrote a blanket guest-ok inside [global]. In Samba a
// share parameter set in [global] is the default for EVERY
// share, so the toggle silently made every share in smb.conf
// -- including shares the user created for authenticated
// access only, [homes] and [printers] -- reachable by an
// unauthenticated LAN guest (mapped by `map to guest`).
// Guest access must stay per-share: `map to guest = Bad User`
// lets an unknown user fall back to the guest account, and
// `usershare allow guests = yes` lets a usershare opt in with
// its own guest_ok=y; a share that never opted in keeps
// Samba's guest-ok=no default and still requires an account.
namespace GlassSambaGuest {

inline QString guestConfContent() {
    return QStringLiteral(
        "# Managed by Vision Settings — guest access to\n"
        "# shared folders. Removing this file (or its\n"
        "# include line in smb.conf) turns guest access off.\n"
        "# No guest ok here: in [global] it would default\n"
        "# every share to guest-accessible; each shared\n"
        "# folder opts in on its own (batch1071).\n"
        "[global]\n"
        "    map to guest = Bad User\n"
        "    usershare allow guests = yes\n");
}

} // namespace GlassSambaGuest
