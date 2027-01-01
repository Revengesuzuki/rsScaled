// A small WPF window for finding out what UI Automation tells about a text that does not fit. Each text says what is wrong with it.
using System;
using System.Windows;
using System.Windows.Controls;

static class Program {
    static Canvas canvas = new Canvas();

    static void Put(FrameworkElement e, double x, double y) {
        Canvas.SetLeft(e, x);
        Canvas.SetTop(e, y);
        canvas.Children.Add(e);
    }

    static Grid Cell(double width, double height, FrameworkElement inside) {
        var grid = new Grid { Width = width, Height = height, ClipToBounds = true };
        grid.Children.Add(inside);
        return grid;
    }

    [STAThread]
    static void Main() {
        Put(new TextBlock { Text = "fits" }, 10, 10);
        Put(Cell(60, 20, new TextBlock { Text = "too wide for its cell in the grid" }), 10, 40);
        Put(Cell(200, 8, new TextBlock { Text = "too high for its cell" }), 10, 70);
        Put(new TextBlock { Text = "own width is too small", Width = 60 }, 10, 100);
        Put(new TextBlock { Text = "own height is too small", Height = 8 }, 10, 130);
        Put(new TextBlock { Text = "shortened with three points", Width = 60, TextTrimming = TextTrimming.CharacterEllipsis }, 10, 160);
        Put(new TextBlock { Text = "wrapped into more lines than there is room for in it", Width = 90, Height = 20, TextWrapping = TextWrapping.Wrap }, 10, 190);
        Put(new Label { Content = "a label that is too narrow", Width = 60 }, 10, 230);
        Put(new Button { Content = "A button that is too narrow", Width = 60 }, 10, 270);
        Put(new CheckBox { Content = "A check box that is too narrow", Width = 60 }, 10, 310);
        Put(new TextBlock { Text = "covered by a field" }, 200, 10);
        Put(new TextBox { Text = "typed", Width = 80 }, 240, 8);
        Put(new TextBlock { Text = "past the right edge of the window" }, 380, 40);
        Put(new TextBlock { Text = "past the lower edge" }, 200, 392);
        Put(new Button { Content = "A button that has room", Width = 160 }, 200, 270);
        var window = new Window { Title = "WPF", Width = 520, Height = 440, Left = 40, Top = 40, Content = canvas };
        new Application().Run(window);
    }
}
