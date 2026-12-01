#include "weblinks.h"

#include "app.h"
#include "widgets.h"

namespace loom::gtk {

namespace {
std::string escText(const std::string &s)
{
    gchar *e = g_markup_escape_text(s.c_str(), -1);
    std::string out = e;
    g_free(e);
    return out;
}
} // namespace

std::string linkifyText(const std::string &text, JsonArray *links)
{
    std::string out = escText(text);
    for (guint i = 0; i < jlen(links); ++i) {
        const std::string t = escText(jstr(jat(links, i), "text")), url = escText(jstr(jat(links, i), "url"));
        if (t.empty() || url.empty())
            continue;
        const size_t at = out.rfind(t);   // the link words sit at the end of Roon's paragraphs
        if (at != std::string::npos)
            out = out.substr(0, at) + "<a href=\"" + url + "\">" + t + "</a>" + out.substr(at + t.size());
    }
    return out;
}

std::string linkMarkup(const std::string &before, const std::string &linkText, const std::string &url, const std::string &after)
{
    return escText(before) + "<a href=\"" + escText(url) + "\">" + escText(linkText) + "</a>" + escText(after);
}

GtkWidget *webLabel(const std::string &markup, std::initializer_list<const char *> classes, float xalign)
{
    GtkWidget *l = gtk_label_new(nullptr);
    gtk_label_set_markup(GTK_LABEL(l), markup.c_str());
    gtk_label_set_xalign(GTK_LABEL(l), xalign);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_hexpand(l, TRUE);
    addClasses(l, classes);
    g_signal_connect(l, "activate-link", G_CALLBACK(+[](GtkLabel *, const char *uri, gpointer) -> gboolean {
        app().openUri(uri);
        return TRUE;
    }), nullptr);
    return l;
}

GtkWidget *webButton(const std::string &text, const std::string &url)
{
    GtkWidget *b = gtk_link_button_new_with_label(url.c_str(), text.c_str());
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(b, GTK_ALIGN_START);
    // the link goes through App::openUri (sandboxed in test runs), never GTK's own launcher
    g_signal_connect(b, "activate-link", G_CALLBACK(+[](GtkLinkButton *lb, gpointer) -> gboolean {
        app().openUri(gtk_link_button_get_uri(lb));
        return TRUE;
    }), nullptr);
    return b;
}

void copyText(const std::string &text)
{
    gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(app().win)), text.c_str());
    app().toast("Copied to clipboard");
}

} // namespace loom::gtk
