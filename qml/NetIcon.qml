import QtQuick
import QtQuick.Shapes

Item {
    id: iconRoot

    property string name: ""
    property real size: 18
    property color color: theme.subtext
    property bool filled: false
    property real strokeWidth: 1.75

    implicitWidth: size
    implicitHeight: size

    readonly property bool endsWithFill: String(name || "").toLowerCase().endsWith("_fill")
    readonly property bool isFilled: filled || endsWithFill

    function canonicalName(raw) {
        let n = String(raw || "").trim().toLowerCase()
        if (n.endsWith("_fill")) n = n.slice(0, n.length - 5)
        if (n === "expand" || n === "sidebar") return "collapse"
        if (n === "sync") return "refresh"
        if (n === "delete") return "trash"
        if (n === "back") return "chevron_left"
        if (n === "globe" || n === "proxy" || n === "mihomo") return "proxies"
        if (n === "settings") return "tools"
        if (n === "overview") return "dashboard"
        if (n === "mesh" || n === "network" || n === "easytier") return "peers"
        if (n === "download" || n === "migration") return "import"
        return n
    }

    readonly property string key: canonicalName(name)
    readonly property bool isSolidOnly: key === "play" || key === "pause" || key === "more"

    function strokePathFor(k) {
        switch (k) {
        case "dashboard":
            return "M 3 5 A 2 2 0 0 1 5 3 H 9 A 2 2 0 0 1 11 5 V 9 A 2 2 0 0 1 9 11 H 5 A 2 2 0 0 1 3 9 Z " +
                   "M 13 5 A 2 2 0 0 1 15 3 H 19 A 2 2 0 0 1 21 5 V 9 A 2 2 0 0 1 19 11 H 15 A 2 2 0 0 1 13 9 Z " +
                   "M 3 15 A 2 2 0 0 1 5 13 H 9 A 2 2 0 0 1 11 15 V 19 A 2 2 0 0 1 9 21 H 5 A 2 2 0 0 1 3 19 Z " +
                   "M 13 15 A 2 2 0 0 1 15 13 H 19 A 2 2 0 0 1 21 15 V 19 A 2 2 0 0 1 19 21 H 15 A 2 2 0 0 1 13 19 Z"
        case "proxies":
            return "M 12 3 A 9 9 0 1 0 12 21 A 9 9 0 1 0 12 3 Z " +
                   "M 3.6 9.5 H 20.4 M 3.6 14.5 H 20.4 " +
                   "M 12 3 C 9.2 6.2 9.2 17.8 12 21 M 12 3 C 14.8 6.2 14.8 17.8 12 21"
        case "peers":
            return "M 6 6 A 2.5 2.5 0 1 0 6 11 A 2.5 2.5 0 1 0 6 6 Z " +
                   "M 18 6 A 2.5 2.5 0 1 0 18 11 A 2.5 2.5 0 1 0 18 6 Z " +
                   "M 12 15 A 2.5 2.5 0 1 0 12 20 A 2.5 2.5 0 1 0 12 15 Z " +
                   "M 8.5 8.5 H 15.5 M 7.4 10.6 L 10.6 15.4 M 16.6 10.6 L 13.4 15.4"
        case "profiles":
            return "M 6 3 H 14 L 19 8 V 19 A 2 2 0 0 1 17 21 H 6 A 2 2 0 0 1 4 19 V 5 A 2 2 0 0 1 6 3 Z " +
                   "M 14 3 V 8 H 19 M 8 13 H 15 M 8 17 H 13"
        case "config":
            return "M 4 7 H 20 M 4 12 H 20 M 4 17 H 20 " +
                   "M 9 5 A 2 2 0 1 0 9 9 A 2 2 0 1 0 9 5 Z " +
                   "M 15 10 A 2 2 0 1 0 15 14 A 2 2 0 1 0 15 10 Z " +
                   "M 10 15 A 2 2 0 1 0 10 19 A 2 2 0 1 0 10 15 Z"
        case "connections":
            return "M 3 12 H 7 L 9.5 5.5 L 14.5 18.5 L 17 12 H 21"
        case "tools":
            return "M 12 8.5 A 3.5 3.5 0 1 0 12 15.5 A 3.5 3.5 0 1 0 12 8.5 Z " +
                   "M 12 3 V 5.2 M 12 18.8 V 21 M 3 12 H 5.2 M 18.8 12 H 21 " +
                   "M 5.6 5.6 L 7.2 7.2 M 16.8 16.8 L 18.4 18.4 M 18.4 5.6 L 16.8 7.2 M 7.2 16.8 L 5.6 18.4"
        case "search":
            return "M 11 4 A 7 7 0 1 0 11 18 A 7 7 0 1 0 11 4 Z M 16.2 16.2 L 20.5 20.5"
        case "bolt":
            return "M 13.2 2.5 L 5.2 13 H 11.4 L 10.6 21.5 L 18.8 11 H 12.6 Z"
        case "refresh":
            return "M 19.5 11.5 A 7.5 7.5 0 1 1 17.3 6.2 M 19.5 4 V 8.5 H 15"
        case "collapse":
            return "M 4 5 A 2 2 0 0 1 6 3 H 18 A 2 2 0 0 1 20 5 V 19 A 2 2 0 0 1 18 21 H 6 A 2 2 0 0 1 4 19 Z M 9.5 3.5 V 20.5"
        case "chevron_right":
            return "M 9.5 6.5 L 15 12 L 9.5 17.5"
        case "chevron_down":
            return "M 6.5 9.5 L 12 15 L 17.5 9.5"
        case "chevron_left":
            return "M 14.5 6.5 L 9 12 L 14.5 17.5"
        case "check":
            return "M 5.5 12.5 L 10 17 L 18.5 7.5"
        case "plus":
            return "M 12 5 V 19 M 5 12 H 19"
        case "shield":
            return "M 12 3 L 19 6 V 11.5 C 19 16.2 15.9 19.6 12 21 C 8.1 19.6 5 16.2 5 11.5 V 6 Z"
        case "router":
            return "M 4 14 A 2 2 0 0 1 6 12 H 18 A 2 2 0 0 1 20 14 V 18 A 2 2 0 0 1 18 20 H 6 A 2 2 0 0 1 4 18 Z " +
                   "M 8 16 H 8.2 M 12 16 H 12.2 M 16 12 V 6 M 13 8.5 C 14.7 6.8 17.3 6.8 19 8.5"
        case "server":
            return "M 4 5 A 2 2 0 0 1 6 3 H 18 A 2 2 0 0 1 20 5 V 8 A 2 2 0 0 1 18 10 H 6 A 2 2 0 0 1 4 8 Z " +
                   "M 4 15 A 2 2 0 0 1 6 13 H 18 A 2 2 0 0 1 20 15 V 18 A 2 2 0 0 1 18 20 H 6 A 2 2 0 0 1 4 18 Z " +
                   "M 8 6.5 H 8.2 M 8 16.5 H 8.2 M 12 6.5 H 16.5 M 12 16.5 H 16.5"
        case "log":
            return "M 5 5 H 19 M 5 10 H 19 M 5 15 H 14 M 5 20 H 11"
        case "folder":
            return "M 3 7 A 2 2 0 0 1 5 5 H 9.5 L 11.5 7.5 H 19 A 2 2 0 0 1 21 9.5 V 18 A 2 2 0 0 1 19 20 H 5 A 2 2 0 0 1 3 18 Z"
        case "info":
            return "M 12 3 A 9 9 0 1 0 12 21 A 9 9 0 1 0 12 3 Z M 12 11 V 16 M 12 7.6 V 8"
        case "up":
            return "M 12 19 V 5 M 6.5 10.5 L 12 5 L 17.5 10.5"
        case "down":
            return "M 12 5 V 19 M 6.5 13.5 L 12 19 L 17.5 13.5"
        case "mode":
            return "M 4 7 H 16 M 13 4 L 16 7 L 13 10 M 20 17 H 8 M 11 14 L 8 17 L 11 20"
        case "memory":
            return "M 6 6 H 18 V 18 H 6 Z M 9.5 9.5 H 14.5 V 14.5 H 9.5 Z " +
                   "M 9 3 V 6 M 15 3 V 6 M 9 18 V 21 M 15 18 V 21 M 3 9 H 6 M 3 15 H 6 M 18 9 H 21 M 18 15 H 21"
        case "wifi":
            return "M 3.5 9.5 C 8.3 5.2 15.7 5.2 20.5 9.5 M 6.8 13 C 9.7 10.4 14.3 10.4 17.2 13 M 10 16.5 C 11.1 15.5 12.9 15.5 14 16.5 M 12 19.3 V 19.6"
        case "lock":
            return "M 6 11 H 18 A 2 2 0 0 1 20 13 V 19 A 2 2 0 0 1 18 21 H 6 A 2 2 0 0 1 4 19 V 13 A 2 2 0 0 1 6 11 Z " +
                   "M 8 11 V 7.5 A 4 4 0 0 1 16 7.5 V 11"
        case "vpn":
            return "M 6 11 H 18 A 2 2 0 0 1 20 13 V 19 A 2 2 0 0 1 18 21 H 6 A 2 2 0 0 1 4 19 V 13 A 2 2 0 0 1 6 11 Z " +
                   "M 8 11 V 7.5 A 4 4 0 0 1 16 7.5 V 11 M 12 14.5 V 17.5"
        case "close":
            return "M 6.5 6.5 L 17.5 17.5 M 17.5 6.5 L 6.5 17.5"
        case "copy":
            return "M 9 9 H 18 A 2 2 0 0 1 20 11 V 19 A 2 2 0 0 1 18 21 H 9 A 2 2 0 0 1 7 19 V 11 A 2 2 0 0 1 9 9 Z " +
                   "M 15 9 V 6 A 2 2 0 0 0 13 4 H 6 A 2 2 0 0 0 4 6 V 14 A 2 2 0 0 0 6 16 H 7"
        case "duplicate":
            return "M 9 9 H 18 A 2 2 0 0 1 20 11 V 19 A 2 2 0 0 1 18 21 H 9 A 2 2 0 0 1 7 19 V 11 A 2 2 0 0 1 9 9 Z " +
                   "M 15 9 V 6 A 2 2 0 0 0 13 4 H 6 A 2 2 0 0 0 4 6 V 14 A 2 2 0 0 0 6 16 H 7 M 13.5 12.5 V 17.5 M 11 15 H 16"
        case "trash":
            return "M 4.5 7 H 19.5 M 9.5 4 H 14.5 M 7 7 L 7.8 19 A 2 2 0 0 0 9.8 21 H 14.2 A 2 2 0 0 0 16.2 19 L 17 7 M 10 11 V 17 M 14 11 V 17"
        case "edit":
            return "M 4 20 H 8 L 18.5 9.5 A 2 2 0 0 0 15.7 6.7 L 5.2 17.2 L 4 20 Z M 13.5 8.8 L 16.3 11.6"
        case "laptop":
            return "M 5 6 A 2 2 0 0 1 7 4 H 17 A 2 2 0 0 1 19 6 V 15 H 5 Z M 3 18 H 21"
        case "code":
            return "M 8.5 7.5 L 4 12 L 8.5 16.5 M 15.5 7.5 L 20 12 L 15.5 16.5 M 13.2 5.5 L 10.8 18.5"
        case "subnet":
            return "M 12 4 V 10 M 5 14 H 19 M 5 14 V 18 M 12 10 V 18 M 19 14 V 18 " +
                   "M 9.5 4 H 14.5 M 3.5 18 H 6.5 M 10.5 18 H 13.5 M 17.5 18 H 20.5"
        case "port":
            return "M 12 3 V 8 M 8 8 H 16 V 13 A 4 4 0 0 1 8 13 Z M 12 17 V 21 M 9.5 5 V 8 M 14.5 5 V 8"
        case "warning":
            return "M 12 3.5 L 21 19.5 H 3 Z M 12 10 V 14 M 12 16.8 V 17.2"
        case "link":
            return "M 9 12 H 15 M 10 8 H 7 A 4 4 0 0 0 7 16 H 10 M 14 8 H 17 A 4 4 0 0 1 17 16 H 14"
        case "layers":
            return "M 12 3 L 3 8 L 12 13 L 21 8 Z M 3 12.5 L 12 17.5 L 21 12.5 M 3 16.5 L 12 21.5 L 21 16.5"
        case "import":
            return "M 12 3 V 15 M 7.5 10.5 L 12 15 L 16.5 10.5 M 4 16 V 19 A 2 2 0 0 0 6 21 H 18 A 2 2 0 0 0 20 19 V 16"
        default:
            return ""
        }
    }

    function fillPathFor(k, fillFlag) {
        if (k === "play") {
            return "M 8.2 5.4 L 19.2 12 L 8.2 18.6 Z"
        }
        if (k === "pause") {
            return "M 7 5.5 A 1.5 1.5 0 0 1 8.5 4 H 9.5 A 1.5 1.5 0 0 1 11 5.5 V 18.5 A 1.5 1.5 0 0 1 9.5 20 H 8.5 A 1.5 1.5 0 0 1 7 18.5 Z " +
                   "M 13 5.5 A 1.5 1.5 0 0 1 14.5 4 H 15.5 A 1.5 1.5 0 0 1 17 5.5 V 18.5 A 1.5 1.5 0 0 1 15.5 20 H 14.5 A 1.5 1.5 0 0 1 13 18.5 Z"
        }
        if (k === "more") {
            return "M 6 10.6 A 1.4 1.4 0 1 0 6 13.4 A 1.4 1.4 0 1 0 6 10.6 Z " +
                   "M 12 10.6 A 1.4 1.4 0 1 0 12 13.4 A 1.4 1.4 0 1 0 12 10.6 Z " +
                   "M 18 10.6 A 1.4 1.4 0 1 0 18 13.4 A 1.4 1.4 0 1 0 18 10.6 Z"
        }
        if (!fillFlag) return ""
        switch (k) {
        case "dashboard":
            return "M 3 5 A 2 2 0 0 1 5 3 H 9 A 2 2 0 0 1 11 5 V 9 A 2 2 0 0 1 9 11 H 5 A 2 2 0 0 1 3 9 Z " +
                   "M 13 5 A 2 2 0 0 1 15 3 H 19 A 2 2 0 0 1 21 5 V 9 A 2 2 0 0 1 19 11 H 15 A 2 2 0 0 1 13 9 Z " +
                   "M 3 15 A 2 2 0 0 1 5 13 H 9 A 2 2 0 0 1 11 15 V 19 A 2 2 0 0 1 9 21 H 5 A 2 2 0 0 1 3 19 Z " +
                   "M 13 15 A 2 2 0 0 1 15 13 H 19 A 2 2 0 0 1 21 15 V 19 A 2 2 0 0 1 19 21 H 15 A 2 2 0 0 1 13 19 Z"
        case "proxies":
            return "M 12 3 A 9 9 0 1 0 12 21 A 9 9 0 1 0 12 3 Z"
        case "peers":
            return "M 6 6 A 2.5 2.5 0 1 0 6 11 A 2.5 2.5 0 1 0 6 6 Z " +
                   "M 18 6 A 2.5 2.5 0 1 0 18 11 A 2.5 2.5 0 1 0 18 6 Z " +
                   "M 12 15 A 2.5 2.5 0 1 0 12 20 A 2.5 2.5 0 1 0 12 15 Z"
        case "profiles":
            return "M 6 3 H 14 L 19 8 V 19 A 2 2 0 0 1 17 21 H 6 A 2 2 0 0 1 4 19 V 5 A 2 2 0 0 1 6 3 Z"
        case "config":
            return "M 9 5 A 2 2 0 1 0 9 9 A 2 2 0 1 0 9 5 Z " +
                   "M 15 10 A 2 2 0 1 0 15 14 A 2 2 0 1 0 15 10 Z " +
                   "M 10 15 A 2 2 0 1 0 10 19 A 2 2 0 1 0 10 15 Z"
        case "tools":
            return "M 12 8.5 A 3.5 3.5 0 1 0 12 15.5 A 3.5 3.5 0 1 0 12 8.5 Z"
        case "bolt":
            return "M 13.2 2.5 L 5.2 13 H 11.4 L 10.6 21.5 L 18.8 11 H 12.6 Z"
        case "shield":
            return "M 12 3 L 19 6 V 11.5 C 19 16.2 15.9 19.6 12 21 C 8.1 19.6 5 16.2 5 11.5 V 6 Z"
        case "layers":
            return "M 12 3 L 3 8 L 12 13 L 21 8 Z"
        default:
            return ""
        }
    }

    readonly property bool skipStroke: isSolidOnly || (isFilled && (key === "dashboard" || key === "bolt"))
    readonly property string activeStrokePath: skipStroke ? "" : strokePathFor(key)
    readonly property string activeFillPath: fillPathFor(key, isFilled)

    Shape {
        width: 24
        height: 24
        preferredRendererType: Shape.GeometryRenderer
        antialiasing: true
        transform: Scale {
            xScale: iconRoot.width / 24.0
            yScale: iconRoot.height / 24.0
        }

        ShapePath {
            strokeColor: "transparent"
            strokeWidth: 0
            fillColor: iconRoot.activeFillPath.length > 0
                ? (iconRoot.isSolidOnly || iconRoot.key === "dashboard" || iconRoot.key === "peers" || iconRoot.key === "config" || iconRoot.key === "bolt"
                    ? iconRoot.color
                    : theme.withAlpha(iconRoot.color, 0.22))
                : "transparent"
            PathSvg { path: iconRoot.activeFillPath }
        }

        ShapePath {
            strokeColor: iconRoot.activeStrokePath.length > 0 ? iconRoot.color : "transparent"
            strokeWidth: iconRoot.strokeWidth
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: iconRoot.activeStrokePath }
        }
    }
}
