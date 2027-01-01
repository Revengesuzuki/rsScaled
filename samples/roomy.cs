// WPF windows as large as a part of the screen, each laid out in another way that programs use, and with nothing wrong at any scale.
// Whatever rsScaled reports about them is a false alarm. The argument names the way.
using System;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Documents;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Shapes;

#if MONITOR
[assembly: System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.8")]     // older ones do not follow a change of the scale
#endif

static class Program {
    static string way = "";

    static TextBlock Text(string s) { return new TextBlock { Text = s, Margin = new Thickness(4) }; }
    static TextBlock Wrapped(string s) { return new TextBlock { Text = s, Margin = new Thickness(4), TextWrapping = TextWrapping.Wrap }; }
    static Button Press(string s) { return new Button { Content = s, Margin = new Thickness(4), Padding = new Thickness(8, 2, 8, 2) }; }

    static T Fill<T>(T panel, params UIElement[] list) where T : Panel {
        foreach (var e in list) panel.Children.Add(e);
        return panel;
    }

    static T Dock_<T>(T e, Dock where) where T : UIElement { DockPanel.SetDock(e, where); return e; }

    const string Long = "This text is long enough to need more than one line in a narrow window, and it has room for that.";

    static UIElement Make() {
        switch (way) {
        case "dock":
            return Fill(new DockPanel(), Dock_(Text("At the top"), Dock.Top), Dock_(Fill(new StackPanel { Orientation = Orientation.Horizontal }, Press("Save"), Press("Close")), Dock.Bottom),
                Dock_(new ListBox { Width = 120, ItemsSource = new[] { "One", "Two" } }, Dock.Left), Wrapped(Long));
        case "wrap": {
            var panel = new WrapPanel();
            for (int i = 1; i <= 30; ++i) panel.Children.Add(Press("Button number " + i));
            return panel;
        }
        case "uniform": {
            var panel = new UniformGrid { Columns = 3 };
            foreach (var s in new[] { "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" }) panel.Children.Add(Press(s));
            return panel;
        }
        case "viewbox":     // everything gets smaller with the window
            return new Viewbox { Child = Fill(new StackPanel { Width = 700 }, Text("Large letters"), Press("A button"), new CheckBox { Content = "A check box" }, new TextBox { Text = "typed" }) };
        case "scroll": {
            var panel = new StackPanel();
            for (int i = 1; i <= 60; ++i) panel.Children.Add(i % 3 == 0 ? (UIElement)Press("Button " + i) : i % 3 == 1 ? (UIElement)Text("Text " + i) : new CheckBox { Content = "Box " + i });
            return new ScrollViewer { Content = panel, HorizontalScrollBarVisibility = ScrollBarVisibility.Auto };
        }
        case "hidden": {    // scrolls without showing it, as for a finger
            var panel = new StackPanel();
            for (int i = 1; i <= 24; ++i) panel.Children.Add(Text("Text " + i));
            return new ScrollViewer { Content = panel, VerticalScrollBarVisibility = ScrollBarVisibility.Hidden };
        }
        case "many": {      // more elements than rsScaled reads
            var panel = new StackPanel();
            for (int i = 1; i <= 8000; ++i) panel.Children.Add(Text("Text " + i));
            return new ScrollViewer { Content = panel };
        }
        case "crowd": {     // nearly as many, all in sight
            var panel = new WrapPanel();
            for (int i = 1; i <= 2000; ++i) panel.Children.Add(new TextBlock { Text = "" + (i % 90 + 10), FontSize = 6, Margin = new Thickness(1) });
            return panel;
        }
        case "lists": {
            var view = new GridView();
            foreach (var s in new[] { "Name", "Length" }) view.Columns.Add(new GridViewColumn { Header = s, Width = 90, DisplayMemberBinding = new System.Windows.Data.Binding(s == "Name" ? "" : "Length") });
            var names = new string[80];
            for (int i = 0; i < names.Length; ++i) names[i] = "A file with quite a long name, number " + i;
            var tree = new TreeView();
            var node = new TreeViewItem { Header = "Folder", IsExpanded = true };
            node.Items.Add(new TreeViewItem { Header = "A file in it" });
            tree.Items.Add(node);
            var data = new DataGrid { ItemsSource = new[] { new { Name = "Printer on the second floor", Pages = 12 }, new { Name = "Other", Pages = 3 } } };
            return Fill(new UniformGrid { Columns = 2 }, new ListView { View = view, ItemsSource = names }, tree, data, new ListBox { ItemsSource = names });
        }
        case "menus": {
            var menu = new Menu();
            foreach (var s in new[] { "_File", "_Edit", "_View", "_Help" }) menu.Items.Add(new MenuItem { Header = s });
            var bar = new ToolBar();
            foreach (var s in new[] { "New", "Open", "Print", "Look for something", "Send to somebody" }) bar.Items.Add(new Button { Content = s });
            var tray = new ToolBarTray();
            tray.ToolBars.Add(bar);
            var status = new StatusBar();
            status.Items.Add(new StatusBarItem { Content = "Ready" });
            status.Items.Add(new StatusBarItem { Content = "Page 1", HorizontalAlignment = HorizontalAlignment.Right });
            return Fill(new DockPanel(), Dock_(menu, Dock.Top), Dock_(tray, Dock.Top), Dock_(status, Dock.Bottom), Wrapped(Long));
        }
        case "tabs": {
            var tabs = new TabControl();
            foreach (var s in new[] { "General", "Paper", "Colours", "Who may print", "Other things", "More of them", "The last one" })
                tabs.Items.Add(new TabItem { Header = s, Content = Fill(new StackPanel(), Text("Page " + s), Press("Change " + s)) });
            return tabs;
        }
        case "watermark": { // a text over an empty field, until somebody types there
            var search = Fill(new Grid { Margin = new Thickness(8), VerticalAlignment = VerticalAlignment.Top }, new TextBox { Padding = new Thickness(2) },
                new TextBlock { Text = "Look for a printer", Foreground = Brushes.Gray, Margin = new Thickness(6, 3, 0, 0), IsHitTestVisible = false });
            var badge = Fill(new Grid { Width = 60, Height = 60, HorizontalAlignment = HorizontalAlignment.Left }, new Rectangle { Fill = Brushes.LightBlue },
                new TextBlock { Text = "3", HorizontalAlignment = HorizontalAlignment.Right, VerticalAlignment = VerticalAlignment.Top });
            return Fill(new StackPanel(), search, badge, Text("Below"));
        }
        case "trimmed":     // three points stand for the end
            return Fill(new StackPanel(), new TextBlock { Text = Long + " " + Long, TextTrimming = TextTrimming.CharacterEllipsis, Margin = new Thickness(4) },
                new TextBlock { Text = Long, TextTrimming = TextTrimming.WordEllipsis, Width = 150, HorizontalAlignment = HorizontalAlignment.Left }, Text("Below"));
        case "right":
            return Fill(new StackPanel { FlowDirection = FlowDirection.RightToLeft }, Text("From right to left"), Press("A button"), new CheckBox { Content = "A check box" },
                new RadioButton { Content = "A choice" }, Wrapped(Long), new GroupBox { Header = "Group", Content = Text("In the group") });
        case "content": {   // more than a text in a control
            var picture = Fill(new StackPanel { Orientation = Orientation.Horizontal }, new Ellipse { Width = 16, Height = 16, Fill = Brushes.Green }, Text("With a picture"));
            var two = Fill(new StackPanel(), new TextBlock { Text = "Two lines", FontWeight = FontWeights.Bold }, new TextBlock { Text = "in one button" });
            var link = new TextBlock { Margin = new Thickness(4) };
            link.Inlines.Add("Read ");
            link.Inlines.Add(new Hyperlink(new Run("the manual")));
            link.Inlines.Add(new Bold(new Run(" first")));
            return Fill(new StackPanel(), new Button { Content = picture, HorizontalAlignment = HorizontalAlignment.Left }, new Button { Content = two }, link,
                new Label { Content = "_Name:" }, new ToggleButton { Content = "On" }, new PasswordBox(), new RichTextBox { Height = 50 },
                new Expander { Header = "Details", Content = Text("Hidden") }, new Expander { Header = "Open details", IsExpanded = true, Content = Text("Shown") });
        }
        case "turned":
            return Fill(new StackPanel(), new TextBlock { Text = "Upwards", LayoutTransform = new RotateTransform(-90), HorizontalAlignment = HorizontalAlignment.Left },
                new Button { Content = "Half as large again", LayoutTransform = new ScaleTransform(1.5, 1.5), HorizontalAlignment = HorizontalAlignment.Left }, Text("Below"));
        case "overlay":     // a message that covers the window for a moment, as at 100%
            return Fill(new Grid(), Fill(new StackPanel(), Text("Under it"), Press("Also under it")),
                new Border { Background = new SolidColorBrush(Color.FromArgb(160, 0, 0, 0)), Child = new TextBlock { Text = "Please wait", Foreground = Brushes.White, HorizontalAlignment = HorizontalAlignment.Center, VerticalAlignment = VerticalAlignment.Center } });
        case "columns": {
            var grid = new Grid();
            foreach (var w in new[] { GridLength.Auto, new GridLength(5), new GridLength(1, GridUnitType.Star) }) grid.ColumnDefinitions.Add(new ColumnDefinition { Width = w });
            for (int i = 0; i < 4; ++i) grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
            var names = new[] { "Name:", "Place:", "Number of pages:", "Note:" };
            for (int i = 0; i < 4; ++i) {
                var label = Text(names[i]);
                var field = i == 3 ? (UIElement)Wrapped(Long) : new TextBox { Margin = new Thickness(2) };
                Grid.SetRow(label, i);
                Grid.SetRow(field, i);
                Grid.SetColumn(field, 2);
                Fill(grid, label, field);
            }
            var splitter = new GridSplitter { HorizontalAlignment = HorizontalAlignment.Stretch };
            Grid.SetColumn(splitter, 1);
            Grid.SetRowSpan(splitter, 4);
            grid.Children.Add(splitter);
            return grid;
        }
        }
        Environment.Exit(2);
        return null;
    }

    [STAThread]
    static void Main(string[] arguments) {
        way = arguments[0];
        var area = SystemParameters.WorkArea;
        // After a change the window keeps its size in units, so that one must not come from the screen.
        bool follows = arguments.Length > 1;
        new Application().Run(new Window { Title = "Roomy", Left = 10, Top = 10, Width = follows ? 640 : area.Width * 0.4, Height = follows ? 520 : area.Height * 0.8, Content = Make() });
    }
}
