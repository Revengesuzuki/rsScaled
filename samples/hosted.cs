// WPF inside a window that is not WPF, and the other way round. The planted one keeps the WPF part as wide as at 100%, while WPF makes
// the texts in it larger. The argument names the way.
using System;
using System.Drawing;
using System.Windows.Forms;
using System.Windows.Forms.Integration;
using System.Windows.Interop;
using Wpf = System.Windows.Controls;

static class Program {
    static float scale;

    static int Px(int n) { return (int)Math.Ceiling(n * scale); }

    static Wpf.StackPanel Inside() {
        var panel = new Wpf.StackPanel { Background = System.Windows.Media.Brushes.White };
        panel.Children.Add(new Wpf.TextBlock { Text = "From WPF:", Margin = new System.Windows.Thickness(4) });
        panel.Children.Add(new Wpf.Button { Content = "Look for other computers", Margin = new System.Windows.Thickness(4) });
        panel.Children.Add(new Wpf.CheckBox { Content = "Tell me", Margin = new System.Windows.Thickness(4) });
        return panel;
    }

    static Label Caption() { return new Label { Text = "From Windows Forms:", AutoSize = true, Location = new Point(Px(12), Px(12)) }; }

    [STAThread]
    static void Main(string[] arguments) {
        using (var g = Graphics.FromHwnd(IntPtr.Zero)) scale = g.DpiX / 96;
        Application.EnableVisualStyles();
        var way = arguments.Length > 0 ? arguments[0] : "host";
        if (way == "inside") {      // Windows Forms in a WPF window
            var controls = new Panel { BackColor = SystemColors.Control };
            controls.Controls.Add(Caption());
            var all = new Wpf.DockPanel();
            var top = Inside();
            Wpf.DockPanel.SetDock(top, Wpf.Dock.Top);
            all.Children.Add(top);
            all.Children.Add(new WindowsFormsHost { Child = controls });
            new System.Windows.Application().Run(new System.Windows.Window { Title = "Hosted", Left = 20, Top = 20, Width = 340, Height = 260, Content = all });
            return;
        }
#if PLANTED
        int width = 165;
#else
        int width = Px(260);
#endif
        var form = new Form { Text = "Hosted", StartPosition = FormStartPosition.Manual, Location = new Point(20, 20), ClientSize = new Size(Px(320), Px(180)), AutoScaleMode = AutoScaleMode.None };
        form.Controls.Add(Caption());
        var place = new Rectangle(Px(12), Px(40), width, Px(110));
        if (way == "child") {       // without the control that Windows Forms has for this, as in a program for Win32
            var parameters = new HwndSourceParameters("part", place.Width, place.Height) { ParentWindow = form.Handle, WindowStyle = 0x50000000 };     // WS_CHILD | WS_VISIBLE
            parameters.SetPosition(place.X, place.Y);
            var source = new HwndSource(parameters) { RootVisual = Inside() };
            form.FormClosed += delegate { source.Dispose(); };
        } else {
            form.Controls.Add(new ElementHost { Bounds = place, Child = Inside() });
        }
        Application.Run(form);
    }
}
