import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "The Team" (dialog_team): the names Roon Labs credits in its own client, and its "Special Thanks". They are Roon's
// credits, not Loom's; the dialog says so.
SheetDialog {
    id: root
    title: "The Team"
    preferredWidth: Kirigami.Units.gridUnit * 28
    preferredHeight: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    Controls.ScrollView {
        implicitHeight: Kirigami.Units.gridUnit * 24
        implicitWidth: Kirigami.Units.gridUnit * 26
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: Kirigami.Units.largeSpacing
            Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Kirigami.Theme.disabledTextColor; text: "These are Roon Labs' credits, as its own app shows them." }
            Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "Danny Dulai, Enno Vandermeer, Mike Fass, Brian Luczkiewicz, Brian Degman, Kevin Pierson, Vova Vialyi, Rob Darling, Genia Dulai, Joel Silber, Ben Coburn, Ivan Kozlov, John Iburg, Allan Hsu, Dylan Caudill, Noris Onea, Julia Tymoshenko, Katia Ivanova, Nathan Frenette, Yaohan Yang, Nathan Schwartz, Ben Delaporte, Pal Bratelund, Brad Paulsen, Russ Babidge, Amy Knowlton, Marat Berenstein, Sonia Livingston, Rebeka Abrudan, Chelsea Hinton, Vinicius Teixeira, Wiehan Britz, David Oliveira, Gabriel Florio, Noah Schairer, Yassine Zaim, Alejandro Lopez Correa, Christian Gomez, Zenit Kovacevic, Justin Peach, Ayo Oshinnaiye, Kirsten Tipton, Jamie Madden, Andrew Vrublevskyi, Wes Campbell, Joshua McPherson, and Evgeniya Mouton." }
            Controls.Label { text: "Special Thanks"; font.weight: Font.DemiBold }
            Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "Andrew Paprocki, Drew Rayman, Sandro Pugliese, Eric Bohnenstiel, Joe Battle, Justus Hanson, Andrew Skey, Marcel van den Heuvel, David Raup, Angus MacDonald, Elliot Fishkin, Roland Vandermeer, Mike Prichinello, Joe Parzick, Justin Cohen, Paul Vandermeer, Anne Vrolyk, Russell Berman, Peter Wellikoff, Jeremiah Boyle, Bob Stuart, Joe Mattiello, Vinnie Yesue, Kamal Aboul-Hosn, Owen Parry, Russell Valiant, Teddy Stotis, Nicolas Hodges, Carl Wright, Nick Lynch, Ronnie Hurley, Aleksey Zaurov, Joe Riggi, Christopher Rieke, Tyler Neylon, Steve Silberman, Eric Stewart, Dipin Sehdev, Bill Leebens, Mark Kurchenko, Alexis Batista, Nuwri Nienkirchen, Max Hutsul, Elena Rusu, and Georges Boris." }
        }
    }
}
