const RECIPE_API = 1;
// The Recab app. Its source is the desktop apps' archive of this system's C library,
// which holds all the apps; FILES takes this one's. No program of ours may be named in
// `deps`: the Recipe of 1.3 would install it over the system's files.
//
// PACKAGE.version and the url and sha256 of SOURCES are filled in by whoever makes a
// system or publishes an update. Recipe starts nothing to install this.
const NEEDS = #{
    outputs: #{ system: "directory" },
    network: ["github.com:443", "release-assets.githubusercontent.com:443", "objects.githubusercontent.com:443"],
    network_max_bytes: 8388608,
};

const ABOUT = #{
    kind: "system",
    category: "utilities",
    libc: ["glibc", "musl"],
    systems: ["levitateos", "acornos", "bloodloss"],
    details: "Recab shows how the two copies of your system differ, copies one to the other, starts the other and installs system releases.",
    homepage: "https://github.com/LevitateOS/desktop-apps",
    license: "MIT OR Apache-2.0",
};

const PACKAGE = #{ name: "recab-gui", version: "0.0.0", description: "The Recab app" };

let deps = ["desktop-libs"];

const SOURCES = #{
    glibc: #{
        url: "https://github.com/LevitateOS/prebuilt/releases/download/unfilled/desktop-apps-levitate.tar.gz",
        sha256: "0000000000000000000000000000000000000000000000000000000000000000",
        strip: false,
        libc: "glibc",
    },
    musl: #{
        url: "https://github.com/LevitateOS/prebuilt/releases/download/unfilled/desktop-apps-acorn.tar.gz",
        sha256: "0000000000000000000000000000000000000000000000000000000000000000",
        strip: false,
        libc: "musl",
    },
};

const FILES = [
    ["glibc/usr/bin/recab-gui", "usr/bin/recab-gui", 0o755],
    ["glibc/usr/share/polkit-1/actions/org.levitateos.recab.policy", "usr/share/polkit-1/actions/org.levitateos.recab.policy", 0o644],
    ["glibc/usr/share/applications/org.levitateos.recab.desktop", "usr/share/applications/org.levitateos.recab.desktop", 0o644],
    ["glibc/usr/share/icons/hicolor/scalable/apps/org.levitateos.recab.svg", "usr/share/icons/hicolor/scalable/apps/org.levitateos.recab.svg", 0o644],
    ["glibc/usr/share/licenses/desktop-apps/LICENSE-MIT", "usr/share/licenses/recab-gui/LICENSE-MIT", 0o644],
    ["glibc/usr/share/licenses/desktop-apps/LICENSE-APACHE", "usr/share/licenses/recab-gui/LICENSE-APACHE", 0o644],
    ["glibc/usr/share/licenses/desktop-apps/NOTICE", "usr/share/licenses/recab-gui/NOTICE", 0o644],
    ["musl/usr/bin/recab-gui", "usr/bin/recab-gui", 0o755],
    ["musl/usr/share/polkit-1/actions/org.levitateos.recab.policy", "usr/share/polkit-1/actions/org.levitateos.recab.policy", 0o644],
    ["musl/usr/share/applications/org.levitateos.recab.desktop", "usr/share/applications/org.levitateos.recab.desktop", 0o644],
    ["musl/usr/share/icons/hicolor/scalable/apps/org.levitateos.recab.svg", "usr/share/icons/hicolor/scalable/apps/org.levitateos.recab.svg", 0o644],
    ["musl/usr/share/licenses/desktop-apps/LICENSE-MIT", "usr/share/licenses/recab-gui/LICENSE-MIT", 0o644],
    ["musl/usr/share/licenses/desktop-apps/LICENSE-APACHE", "usr/share/licenses/recab-gui/LICENSE-APACHE", 0o644],
    ["musl/usr/share/licenses/desktop-apps/NOTICE", "usr/share/licenses/recab-gui/NOTICE", 0o644],
];
