using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;

namespace TrainerApp;

public partial class App : System.Windows.Application
{
    // A bug in a handler (bad module data, an unexpected input) shows in the note line instead of closing the window
    // mid-game, which would also drop every cheat it controls.
    public App() => DispatcherUnhandledException += (_, e) =>
    {
        if (MainWindow is TrainerApp.MainWindow w) { w.ShowError(e.Exception.GetType().Name + ": " + e.Exception.Message); e.Handled = true; }
    };

    // An open drop-down holds the mouse, so the wheel reached the box and scrolled the page under the open list, which
    // stayed put (seen 2026-11-22). While open, the wheel scrolls the list instead.
    void ComboWheel(object sender, MouseWheelEventArgs e)
    {
        var box = (ComboBox)sender;
        if (!box.IsDropDownOpen || box.Template.FindName("dropScroll", box) is not ScrollViewer list) return;
        for (var i = 0; i < 3; i++) { if (e.Delta > 0) list.LineUp(); else list.LineDown(); }
        e.Handled = true;
    }

    // Hovering an item focuses it (ComboBox.NotifyComboBoxItemEnter) and focus brings it into view, so a half-visible
    // item at the list's edge scrolled the list under a still mouse, item after item (seen 2026-11-22). The item under
    // the mouse is already on screen; keyboard moves and the selected item on opening still scroll.
    void ComboItemIntoView(object sender, RequestBringIntoViewEventArgs e)
    {
        if (((ComboBoxItem)sender).IsMouseOver && Mouse.LeftButton == MouseButtonState.Released) e.Handled = true;
    }
}
