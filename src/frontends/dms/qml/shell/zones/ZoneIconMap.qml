import QtQuick
import Loom

// Roon's zone icon keys (the zone_<key>_icon assets, popup_zone_icon_picker) and the Material symbol
// that stands for each in DMS. `icons` is Roon's picker order: the default tile, then customzoneicons.
QtObject {
    readonly property var icons: [
        ["default", "speaker"], ["sofa", "weekend"], ["chair", "chair"], ["livingroom", "weekend"], ["bedroom", "bed"], ["bed", "bed"],
        ["bunkbed", "single_bed"], ["desk", "desk"], ["desk2", "desk"], ["desk3", "desk"], ["diningroom", "dining"], ["bookshelf", "shelves"],
        ["fireplace", "fireplace"], ["hometheater", "theaters"], ["theater", "theaters"], ["theater2", "theaters"], ["tv", "tv"],
        ["listeningroom", "speaker_group"], ["gameroom", "sports_esports"], ["silverware", "restaurant"], ["coffee", "coffee"], ["pan", "skillet"],
        ["shower", "shower"], ["sink", "faucet"], ["toilet", "wc"], ["bathtub", "bathtub"], ["bar", "liquor"], ["beermug", "sports_bar"],
        ["martini", "local_bar"], ["artistcanvas", "palette"], ["garage", "garage"], ["garden", "yard"], ["grill", "outdoor_grill"],
        ["weights", "fitness_center"], ["basketball", "sports_basketball"], ["football", "sports_football"], ["hoop", "sports_basketball"],
        ["animalhead", "pets"], ["dog", "pets"], ["bed2", "bed"], ["trophy", "trophy"], ["pool", "pool"], ["jacuzzi", "hot_tub"],
        ["patio", "deck"], ["house", "home"], ["rooftop", "roofing"], ["doghouse", "cottage"], ["saw", "carpenter"], ["car", "directions_car"],
        ["earbuds", "earbuds"], ["headphones", "headphones"], ["boombox", "radio"], ["tablet", "tablet"], ["phone", "smartphone"],
        ["laptop", "laptop"], ["woman", "woman"], ["man", "man"], ["boy", "boy"], ["girl", "girl"]
    ]
    function symbol(key) {
        for (let i = 0; i < icons.length; i++)
            if (icons[i][0] === key) return icons[i][1];
        return "speaker";
    }
}
