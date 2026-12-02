.pragma library
// Roon's zone icon keys (popup_zone_icon_picker, the zone_<key>_icon assets) with the closest Breeze icon and a
// caption: [key, Breeze icon, caption]. Shared by the icon picker, the zone picker rows and Zone settings.
var icons = [
    ["default", "audio-speakers", "Default icon"],
    ["sofa", "audio-speakers", "Sofa"], ["chair", "audio-speakers", "Chair"], ["livingroom", "go-home", "Living room"],
    ["bedroom", "go-home", "Bedroom"], ["bed", "audio-speakers", "Bed"], ["bunkbed", "audio-speakers", "Bunk bed"],
    ["desk", "computer", "Desk"], ["desk2", "computer", "Desk 2"], ["desk3", "computer", "Desk 3"],
    ["diningroom", "food", "Dining room"], ["bookshelf", "bookmarks", "Bookshelf"], ["fireplace", "go-home", "Fireplace"],
    ["hometheater", "video-television", "Home theater"], ["theater", "video-television", "Theater"],
    ["theater2", "video-television", "Theater 2"], ["tv", "video-television", "TV"], ["listeningroom", "audio-speakers", "Listening room"],
    ["gameroom", "input-gaming", "Game room"], ["silverware", "food", "Silverware"], ["coffee", "food", "Coffee"],
    ["pan", "food", "Pan"], ["shower", "go-home", "Shower"], ["sink", "go-home", "Sink"], ["toilet", "go-home", "Toilet"],
    ["bathtub", "go-home", "Bathtub"], ["bar", "food", "Bar"], ["beermug", "food", "Beer mug"], ["martini", "food", "Martini"],
    ["artistcanvas", "draw-brush", "Artist canvas"], ["garage", "car", "Garage"], ["garden", "go-home", "Garden"],
    ["grill", "food", "Grill"], ["weights", "games-highscores", "Weights"], ["basketball", "games-highscores", "Basketball"],
    ["football", "games-highscores", "Football"], ["hoop", "games-highscores", "Hoop"], ["animalhead", "animal", "Animal head"],
    ["dog", "animal", "Dog"], ["bed2", "audio-speakers", "Bed 2"], ["trophy", "games-highscores", "Trophy"],
    ["pool", "go-home", "Pool"], ["jacuzzi", "go-home", "Jacuzzi"], ["patio", "go-home", "Patio"], ["house", "go-home", "House"],
    ["rooftop", "go-home", "Rooftop"], ["doghouse", "animal", "Doghouse"], ["saw", "tools", "Saw"], ["car", "car", "Car"],
    ["earbuds", "audio-headphones", "Earbuds"], ["headphones", "audio-headphones", "Headphones"], ["boombox", "radio", "Boombox"],
    ["tablet", "tablet", "Tablet"], ["phone", "smartphone", "Phone"], ["laptop", "computer-laptop-symbolic", "Laptop"],
    ["woman", "user", "Woman"], ["man", "user", "Man"], ["boy", "user", "Boy"], ["girl", "user", "Girl"]
];

function iconFor(key) {
    var k = key || "default";
    for (var i = 0; i < icons.length; i++)
        if (icons[i][0] === k)
            return icons[i][1];
    return "audio-speakers";
}
