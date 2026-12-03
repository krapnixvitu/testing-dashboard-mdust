import QtQuick
import QtQuick.Window

// One-pedal-drive accelerator position.
//
// A vertical track split into the three OPD zones, with a marker showing where
// the pedal actually is. The driver reads position and zone proximity in one
// glance: there are no labels on the bar, because a colour boundary is faster
// to read at speed than a word is.
//
// Drive only. In Neutral and Reverse the zones mean nothing, so showing the bar
// would be showing a scale that does not apply.
Item {
    id: root

    // -- Public API --
    property real pedalPercent: 0.0   // 0-100
    property bool active: false       // true only in Drive
    // Where the VCU's zones are right now, in percent of travel: bind to
    // backend.pedalRegenEnd / pedalCoastEnd. NaN (the default) means the
    // motor speed, and so the curve, is unknown: the track is drawn in the
    // no-data grey with only the marker on it.
    property real regenEnd: NaN
    property real coastEnd: NaN
    // The card the bar sits on. Used to round the track's corners; see
    // cornerMask below.
    property color backgroundColor: "#1E1E1E"

    // -- Sizing --
    // Against the 800x480 reference design; see RaceDashboard._uiScale.
    property real uiScale: 1.0
    function px(n) { return Math.round(n * uiScale) }

    // -- Theme colors --
    property color textColor: "#E0E0E0"

    // ===========================================
    // ZONE BOUNDARIES
    // ===========================================
    // The percentages at which one-pedal drive changes behaviour: below
    // _regenTop the motor regenerates, above _coastTop it drives, and between
    // them the car freewheels.
    //
    // They MOVE WITH SPEED, because the VCU's do. From 10 km/h up they sit at
    // 25 and 35 %. Below 10 km/h the regen zone shrinks (gone at 5 km/h), and
    // below 5 km/h the coast band does (gone at 3 km/h), so a stopped car pulls
    // away on the first millimetre of pedal. This bar used to draw the
    // full-speed zones at every speed, so that nothing would shift under the
    // driver's foot -- and so at walking pace it showed regen under the marker
    // while the car was driving forward. The driver knows the zones shrink;
    // the bar now shows what the car is actually doing (decision D29).
    //
    // The curve is computed in C++ (src/VcuOnePedal.h, a copy of the VCU's
    // one_pedal.hpp), not here. This bar only draws it.
    readonly property bool _zonesKnown: isFinite(regenEnd) && isFinite(coastEnd)
    property real _regenTop: _zonesKnown ? Math.max(0, Math.min(100, regenEnd)) : 0   // %
    property real _coastTop: _zonesKnown ? Math.max(_regenTop, Math.min(100, coastEnd)) : 0   // %

    // Speed arrives every 200 ms. Gliding over the same 200 ms moves the
    // boundaries the way the car slows rather than in steps. Linear for the
    // same reason the marker is: it must not lead or lag what the VCU does.
    Behavior on _regenTop { NumberAnimation { duration: 200; easing.type: Easing.Linear } }
    Behavior on _coastTop { NumberAnimation { duration: 200; easing.type: Easing.Linear } }

    // "No data" grey, as everywhere else on the dashboard: the pedal is known
    // but the speed, and so where the zones are, is not.
    readonly property color _unknownColor: "#6B7280"

    // Regen borrows the blue that POWER already uses for regeneration, so the
    // two agree about what colour recovering energy is.
    readonly property color _regenColor: "#40C4FF"
    // Coast is the same tone as an unselected gear letter and the team logo in
    // the right card: the text colour at 0.2 opacity over the card, which lands
    // at #454545.
    //
    // Expressed as an opacity rather than a baked hex so all three stay matched
    // if textColor or the card background ever change. It used to be its own
    // #3E434A, which is why it read as not quite belonging to the same family.
    //
    // Still deliberately not #6B7280: that grey means "no data" everywhere else
    // on this dashboard, and coasting is a real state rather than a missing one.
    readonly property real _dimOpacity: 0.2
    // Teal. Previously amber, which collided with the "warning" meaning amber
    // carries everywhere else on this dashboard; this says nothing but "powered".
    //
    // Note the cost: coast and drive are now both dark, so the boundary between
    // them relies on hue rather than brightness and is less punchy at a glance
    // than grey-against-amber was. The marker is what the driver actually tracks,
    // so this is a fair trade, but it is the thing to look at first if the zones
    // turn out to be hard to separate on the real panel in daylight.
    readonly property color _driveColor: "#007766"

    // -- Internal geometry --
    // 280, not 294. The alert banner slides up over the footer and the bottom
    // ~20 px of the cards, and at 294 the percentage readout ended only 14 px
    // above the card bottom -- so an active alert clipped the digits on both
    // panels (by 6 px at 800x480, 8 px at 1024x600). Shortening the bar clears
    // it with room to spare rather than relying on the banner staying small.
    readonly property real _barHeight: px(280)
    readonly property real _gap: px(6)
    readonly property real _readoutHeight: px(28)
    readonly property real _radius: px(8)

    // Device-pixel snapping.
    //
    // Rounding to whole *logical* pixels is not enough. On a HiDPI screen -- the
    // dev machine runs 1.5x -- a logical integer lands on a half device pixel, and
    // a 1 px logical edge is 1.5 device pixels. As the marker steps, its top and
    // bottom edges resolve onto different physical rows on different frames, and
    // the edging appears to detach from the white core while it moves. Snapping to
    // device pixels puts every edge on a real pixel boundary, so nothing shimmers.
    //
    // Same reasoning as the SVG rasterisation in HazardIndicator.qml: logical
    // pixels are not what the panel actually draws.
    readonly property real _dpr: Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio : 1.0
    function snap(v) { return Math.round(v * _dpr) / _dpr }

    readonly property real _markerThickness: snap(px(6))

    readonly property real _clamped: Math.max(0, Math.min(100, pedalPercent))

    width: px(56)
    height: _barHeight + _gap + _readoutHeight

    // Gone entirely once the close animation has finished, rather than sitting
    // there at zero height.
    visible: root.active || clipper.height > 0

    // Fills in between CAN samples so the marker glides rather than steps.
    // Linear and short on purpose: anything longer or eased would lead, lag or
    // overshoot what the pedal actually did, and this is a direct readout of a
    // driver input rather than a trend.
    Behavior on pedalPercent {
        NumberAnimation { duration: 100; easing.type: Easing.Linear }
    }

    // ===========================================
    // BAR -- revealed bottom to top
    // ===========================================
    // The reveal is a wipe, not a squash: the bands keep their true heights and
    // the clipper uncovers them from the bottom. The bands do move with speed
    // (see ZONE BOUNDARIES), but the reveal itself never resizes them, so the
    // bar appearing never looks like the zones changing.
    Item {
        id: clipper
        anchors.left: parent.left
        anchors.right: parent.right
        y: root._barHeight - height
        height: root.active ? root._barHeight : 0
        clip: true

        Behavior on height {
            NumberAnimation { duration: 560; easing.type: Easing.OutCubic }
        }

        Item {
            id: bands
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: root._barHeight

            // The bands are square-cornered: any of them can be the bottom one
            // (below 3 km/h drive reaches all the way down), and one only a few
            // pixels tall cannot carry an 8 px radius. cornerMask rounds the
            // track as a whole instead.

            // Regen -- the bottom of the travel.
            Rectangle {
                id: regenBand
                visible: root._zonesKnown
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: parent.height * (root._regenTop / 100.0)
                color: root._regenColor
            }

            // Coast -- between regen and drive.
            Rectangle {
                id: coastBand
                visible: root._zonesKnown
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: regenBand.top
                height: parent.height * ((root._coastTop - root._regenTop) / 100.0)
                color: root.textColor
                opacity: root._dimOpacity
            }

            // Drive -- everything above coast.
            Rectangle {
                id: driveBand
                visible: root._zonesKnown
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: coastBand.top
                color: root._driveColor
            }

            // Speed unknown: no zones to draw. The whole track goes grey and
            // only the marker remains, which is still a real reading.
            Rectangle {
                anchors.fill: parent
                visible: !root._zonesKnown
                color: root._unknownColor
                opacity: 0.35
            }

            // ===========================================
            // MARKER
            // ===========================================
            // The marker centre tracks the pedal, but its travel is inset by
            // half its thickness at each end so it sits flush at 0 and 100
            // rather than hanging half outside the track. Without the inset the
            // extremes -- the two positions worth reading precisely -- would be
            // the two that are half hidden.
            Rectangle {
                id: marker
                anchors.left: parent.left
                anchors.right: parent.right
                height: root._markerThickness

                // Snapped to device pixels, not logical ones -- see _dpr above.
                // Without this the edging shimmers against the core as the marker
                // travels, which reads as the dark lines lagging behind the white
                // bar. They never were separate parts; they were landing on
                // different physical rows from one frame to the next.
                y: root.snap((parent.height - height) * (1.0 - root._clamped / 100.0))

                // Plain white, no edging.
                //
                // It previously had a dark line along its top and bottom edges,
                // on the reasoning that white on amber was the weakest pairing
                // it had to survive. The drive band is teal now, so every band
                // is dark and white stands off all three on its own. Being
                // tried without the edging to confirm that.
                //
                // If it does need bringing back: the edging was the marker
                // rectangle itself showing through above and below an inset
                // white core -- NOT `border` (always all four sides, which caps
                // the ends and reads as inset rather than spanning), and NOT two
                // separate line items (they drifted against the core as it moved).
                color: "#FFFFFF"
            }

            // Rounds the track's corners by painting the card colour over
            // them: a ring whose inner edge is a rounded rectangle exactly the
            // size of the track, drawn on top of the bands and the marker. The
            // clipper cuts away everything outside the track, so only the four
            // corner slivers are ever visible.
            //
            // A ring rather than a mask effect (MultiEffect, OpacityMask):
            // those need modules the Pi's Qt install may not carry, and a
            // missing module stops the whole dashboard loading.
            Rectangle {
                id: cornerMask
                readonly property real _ring: root._radius
                x: -_ring
                y: -_ring
                width: parent.width + 2 * _ring
                height: parent.height + 2 * _ring
                // A border's inner edge is rounded by radius - border.width, so
                // this leaves exactly root._radius on the track.
                radius: root._radius + _ring
                color: "transparent"
                border.width: _ring
                border.color: root.backgroundColor
            }
        }
    }

    // ===========================================
    // READOUT
    // ===========================================
    Item {
        id: readout
        anchors.left: parent.left
        anchors.right: parent.right
        y: root._barHeight + root._gap
        height: root._readoutHeight

        opacity: root.active ? 1.0 : 0.0
        // Trails the bar rather than arriving with it, so the eye follows the
        // wipe up and finds the number already there.
        Behavior on opacity {
            SequentialAnimation {
                PauseAnimation { duration: 300 }
                NumberAnimation { duration: 240 }
            }
        }

        // Measured rather than guessed. Reserving the width of the widest value
        // the readout can show keeps the percent sign still while the digits
        // change, and measuring it from the resolved font means it stays
        // correct on the Pi, whose fonts are not the dev machine fonts.
        TextMetrics {
            id: widestValue
            font: pedalNumber.font
            text: "100"
        }

        Row {
            anchors.centerIn: parent
            spacing: root.px(3)

            Text {
                id: pedalNumber
                width: widestValue.width
                horizontalAlignment: Text.AlignRight
                text: Math.round(root._clamped).toString()
                font.pixelSize: root.px(22)
                font.weight: Font.Bold
                font.family: "Segoe UI"
                // Tabular figures: every digit gets the same advance width, so
                // the number does not shimmer as it counts.
                font.features: { "tnum": 1 }
                color: root.textColor
            }

            Text {
                text: "%"
                font.pixelSize: root.px(16)
                font.family: "Segoe UI"
                // Same colour and weight of presence as the number. It was dimmed
                // to 55 % to push it into the background, which made it read as a
                // greyed-out unit rather than part of the value.
                color: root.textColor
                anchors.bottom: parent.bottom
                anchors.bottomMargin: root.px(3)
            }
        }
    }
}
