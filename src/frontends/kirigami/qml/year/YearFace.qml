import QtQuick
import LoomKirigami

// An artist's portrait (initials without one) that a share card waits for.
PersonAvatar {
    id: root
    required property YearStyle st
    readonly property YearPending pending: YearPending { st: root.st; status: root.status }
    requestSize: 512
}
