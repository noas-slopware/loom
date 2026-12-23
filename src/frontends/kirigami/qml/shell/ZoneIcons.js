.pragma library
// Roon's zone icon keys (popup_zone_icon_picker, the zone_<key>_icon assets) with the closest Breeze icon and a
// caption: [key, Breeze icon, caption]. Shared by the icon picker, the zone picker rows and Zone settings.
var icons = [
    ["default", "loom-speaker-symbolic", "Default icon"],
    ["sofa", "loom-speaker-symbolic", "Sofa"], ["chair", "loom-speaker-symbolic", "Chair"], ["livingroom", "go-home", "Living room"],
    ["bedroom", "go-home", "Bedroom"], ["bed", "loom-speaker-symbolic", "Bed"], ["bunkbed", "loom-speaker-symbolic", "Bunk bed"],
    ["desk", "computer-symbolic", "Desk"], ["desk2", "computer-symbolic", "Desk 2"], ["desk3", "computer-symbolic", "Desk 3"],
    ["diningroom", "food", "Dining room"], ["bookshelf", "bookmarks", "Bookshelf"], ["fireplace", "go-home", "Fireplace"],
    ["hometheater", "video-television-symbolic", "Home theater"], ["theater", "video-television-symbolic", "Theater"],
    ["theater2", "video-television-symbolic", "Theater 2"], ["tv", "video-television-symbolic", "TV"], ["listeningroom", "loom-speaker-symbolic", "Listening room"],
    ["gameroom", "input-gaming", "Game room"], ["silverware", "food", "Silverware"], ["coffee", "food", "Coffee"],
    ["pan", "food", "Pan"], ["shower", "go-home", "Shower"], ["sink", "go-home", "Sink"], ["toilet", "go-home", "Toilet"],
    ["bathtub", "go-home", "Bathtub"], ["bar", "food", "Bar"], ["beermug", "food", "Beer mug"], ["martini", "food", "Martini"],
    ["artistcanvas", "draw-brush", "Artist canvas"], ["garage", "car", "Garage"], ["garden", "go-home", "Garden"],
    ["grill", "food", "Grill"], ["weights", "games-highscores", "Weights"], ["basketball", "games-highscores", "Basketball"],
    ["football", "games-highscores", "Football"], ["hoop", "games-highscores", "Hoop"], ["animalhead", "animal", "Animal head"],
    ["dog", "animal", "Dog"], ["bed2", "loom-speaker-symbolic", "Bed 2"], ["trophy", "games-highscores", "Trophy"],
    ["pool", "go-home", "Pool"], ["jacuzzi", "go-home", "Jacuzzi"], ["patio", "go-home", "Patio"], ["house", "go-home", "House"],
    ["rooftop", "go-home", "Rooftop"], ["doghouse", "animal", "Doghouse"], ["saw", "tools", "Saw"], ["car", "car", "Car"],
    ["earbuds", "audio-headphones-symbolic", "Earbuds"], ["headphones", "audio-headphones-symbolic", "Headphones"], ["boombox", "radio", "Boombox"],
    ["tablet", "tablet", "Tablet"], ["phone", "smartphone-symbolic", "Phone"], ["laptop", "computer-laptop-symbolic", "Laptop"],
    ["woman", "user", "Woman"], ["man", "user", "Man"], ["boy", "user", "Boy"], ["girl", "user", "Girl"]
];

function iconFor(key) {
    var k = key || "default";
    for (var i = 0; i < icons.length; i++)
        if (icons[i][0] === k)
            return icons[i][1];
    return "loom-speaker-symbolic";
}
