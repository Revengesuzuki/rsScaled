// A WPF window with planted layout bugs (csc /define:PLANTED) and without. WPF makes everything larger by the same factor, but
// this window is as large as the screen allows, as many are. So at 150% it has less room for the same things.
using System;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Windows.Media;

static class Program {
    static TextBlock Text(string s) { return new TextBlock { Text = s, Margin = new Thickness(0, 4, 0, 4) }; }

    static T At<T>(T e, int row, int column) where T : UIElement {
        Grid.SetRow(e, row);
        Grid.SetColumn(e, column);
        return e;
    }

    static StackPanel Stack(params UIElement[] list) {
        var panel = new StackPanel { Margin = new Thickness(12) };
        foreach (var e in list) panel.Children.Add(e);
        return panel;
    }

    // What to copy, a tall column. The buttons are at the bottom of the window.
    static UIElement Left() {
        var column = Stack(
            new TextBlock { Text = "What to copy", FontSize = 20 },
            Text("Your files are copied every night"),
            new CheckBox { Content = "Documents and pictures", Margin = new Thickness(0, 6, 0, 6) },
            new CheckBox { Content = "Music", Margin = new Thickness(0, 6, 0, 6) },
            new Label { Content = "_Folder for the copies:", Padding = new Thickness(0, 4, 0, 4) },
            new TextBox { Text = "D:\\Copies", Name = "Folder" },
            new GroupBox { Header = "When", Margin = new Thickness(0, 8, 0, 8), Content = Stack(
                new RadioButton { Content = "Every night" }, new RadioButton { Content = "When the computer is idle" }) },
            new ComboBox { ItemsSource = new[] { "One year", "Two years" }, SelectedIndex = 0 },
            new Slider { Margin = new Thickness(0, 8, 0, 8) },
            new ListBox { ItemsSource = new[] { "Monday", "Tuesday", "A day with a name that is too long for this narrow list" }, Height = 90 },
            new Expander { Header = "Details", IsExpanded = true, Content = Text("Copies are made with the time of the file") },
            Text("Copies of the last week are kept"),
            Text("Older copies are removed"),
            new CheckBox { Content = "Tell me when it is done", Margin = new Thickness(0, 6, 0, 6) },
            Text("The disk has room for 40 more copies"));
        var buttons = new StackPanel { Orientation = Orientation.Horizontal, Margin = new Thickness(12), VerticalAlignment = VerticalAlignment.Bottom };
        foreach (var name in new[] { "More", "Save", "Close" })
            buttons.Children.Add(new Button { Content = name, Name = name, MinWidth = 90, Margin = new Thickness(0, 0, 8, 0), Padding = new Thickness(8, 3, 8, 3) });
        ((Button)buttons.Children[0]).Click += delegate { More().Show(); };
#if PLANTED
        var grid = new Grid();      // bug: the buttons lie on the column when that is taller
        grid.Children.Add(column);
        grid.Children.Add(buttons);
        return grid;
#else
        var dock = new DockPanel();
        DockPanel.SetDock(buttons, Dock.Bottom);
        dock.Children.Add(buttons);
        dock.Children.Add(new ScrollViewer { Content = column, VerticalScrollBarVisibility = ScrollBarVisibility.Auto });
        return dock;
#endif
    }

    // Labels beside fields
    static UIElement Right() {
        var grid = new Grid { Margin = new Thickness(12) };
#if PLANTED
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });      // bug: takes what is left
#else
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });
#endif
#if PLANTED
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(260) });
#else
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
#endif
        for (int i = 0; i < 6; ++i)
            grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        grid.Children.Add(At(Text("Name of the computer in the office:"), 0, 0));
        grid.Children.Add(At(new TextBox { Name = "Computer", Margin = new Thickness(0, 2, 0, 2) }, 0, 1));
        grid.Children.Add(At(Text("Who may read them:"), 1, 0));
        var readers = Text("Everybody in this house");
#if !PLANTED
        readers.TextWrapping = TextWrapping.Wrap;
#endif
        grid.Children.Add(At(readers, 1, 1));
        grid.Children.Add(At(new Button { Content = "Look for other computers", Name = "Look", Margin = new Thickness(0, 4, 6, 4) }, 2, 0));
        grid.Children.Add(At(new TextBlock { Text = "This text is long and has as many lines as it needs, however narrow the window is.", TextWrapping = TextWrapping.Wrap }, 3, 1));
        grid.Children.Add(At(new TextBlock { Text = "This one is long too, and three points stand for its end.", TextTrimming = TextTrimming.CharacterEllipsis }, 4, 1));
        var tabs = new TabControl { Margin = new Thickness(0, 8, 0, 0) };
        tabs.Items.Add(new TabItem { Header = "Last copies", Content = new ListView { ItemsSource = new[] { "Yesterday at 22:10", "Today at 9:40" }, Height = 80 } });
        tabs.Items.Add(new TabItem { Header = "Problems", Content = Text("There are none") });
        Grid.SetColumnSpan(tabs, 2);
        grid.Children.Add(At(tabs, 5, 0));
        return grid;
    }

    static Window More() {
        return new Window { Title = "More", SizeToContent = SizeToContent.WidthAndHeight, Left = 200, Top = 120, Content = Stack(
            Text("Copies are removed after one year"), new Button { Content = "Remove old copies" }, new ProgressBar { Height = 12, Value = 40 },
            new Border { FlowDirection = FlowDirection.RightToLeft, Child = Text("From right to left") }) };
    }

    [STAThread]
    static void Main() {
        var grid = new Grid();
        grid.ColumnDefinitions.Add(new ColumnDefinition());
        grid.ColumnDefinitions.Add(new ColumnDefinition());
        grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        grid.RowDefinitions.Add(new RowDefinition());
        grid.RowDefinitions.Add(new RowDefinition { Height = GridLength.Auto });
        var menu = new Menu();
        menu.Items.Add(new MenuItem { Header = "_File" });
        menu.Items.Add(new MenuItem { Header = "_Help" });
        Grid.SetColumnSpan(menu, 2);
        grid.Children.Add(menu);
        grid.Children.Add(At(Left(), 1, 0));
        grid.Children.Add(At(Right(), 1, 1));
        var status = new StatusBar();
        status.Items.Add(new StatusBarItem { Content = "Last copy: yesterday" });
        Grid.SetColumnSpan(status, 2);
        grid.Children.Add(At(status, 2, 0));
        var area = SystemParameters.WorkArea;
        var window = new Window { Title = "Backup", Left = 10, Top = 10, Width = area.Width * 0.5, Height = area.Height * 0.9, Content = grid };
        new Application().Run(window);
    }
}
