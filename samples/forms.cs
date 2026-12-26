// The Windows Forms counterpart of sample.cpp. Written for the C# 5 compiler that comes with Windows.
using System;
using System.Drawing;
using System.Drawing.Text;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

// Draws with a font that only this program knows, as programs do that bring their own.
class OwnFont : Control
{
    readonly PrivateFontCollection fonts = new PrivateFontCollection();

    public OwnFont()
    {
        byte[] file = File.ReadAllBytes(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Fonts), "arial.ttf"));
        IntPtr memory = Marshal.AllocCoTaskMem(file.Length);
        Marshal.Copy(file, 0, memory, file.Length);
        fonts.AddMemoryFont(memory, file.Length);
        Font = new Font(fonts.Families[0], 9f);
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        for (int i = 0; i < 5; ++i)
            e.Graphics.DrawString(Text, Font, Brushes.Black, 0, 0);
    }
}

// Fails to draw itself while rsScaled looks. The program says nothing about it, and Windows Forms leaves a red cross.
class Breaks : Control
{
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr GetModuleHandle(string name);

    protected override void OnPaint(PaintEventArgs e)
    {
        if (SampleForm.Cross && (GetModuleHandle("rsscaled-probe.dll") != IntPtr.Zero || GetModuleHandle("rsscaled-probe32.dll") != IntPtr.Zero))
            throw new InvalidOperationException();
        TextRenderer.DrawText(e.Graphics, Text, Font, Point.Empty, ForeColor);
    }
}

class SampleForm : Form
{
    public static bool Cross;

    static T Put<T>(Control parent, T control, string text, int x, int y, int w, int h) where T : Control
    {
        control.Text = text;
        control.SetBounds(x, y, w, h);
        parent.Controls.Add(control);
        return control;
    }

    Label idle, size;
    GroupBox old;

    SampleForm()
    {
        SuspendLayout();
        Text = "Backup settings";
        Font = new Font("Segoe UI", 9f);
        AutoScaleDimensions = new SizeF(96f, 96f);
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = Unaware ? new Size(1000, 600) : new Size(660, 284);

        Put(this, new Label(), "Folder", 16, 18, 90, 20);
        Put(this, new TextBox(), "D:\\Backup", 116, 14, 200, 24);
        Put(this, new CheckBox(), "Run every evening", 16, 50, 200, 24);

        // Correct in both: a see-through label repaints the form behind it.
        Label clear = Put(this, new Label(), "Last run: yesterday", 16, 84, 200, 20);
        clear.BackColor = Color.Transparent;

        // Correct in both: the text may end with "...".
        Label shortened = Put(this, new Label(), "D:\\Backup\\2026\\December\\a very long name for one single file.zip", 16, 112, 220, 20);
        shortened.AutoEllipsis = true;

        // Drawn with GDI+. bug: anchored by a width in pixels, see OnLoad
        size = Put(this, new Label(), "Free space: 212 GB", 340, 84, 130, 20);
        size.UseCompatibleTextRendering = true;

        // Correct in both. If looking at the program harms its font, it ends with an exception.
        Put(this, new OwnFont(), "Next run: 20:00", 490, 130, 130, 20);

        Put(this, new Breaks(), "One disk is full", 490, 160, 130, 20);

        TabControl tabs = Put(this, new TabControl(), "", 16, 140, 300, 100);
        TabPage first = new TabPage("Files"), second = new TabPage("Schedule");
        tabs.TabPages.Add(first);
        tabs.TabPages.Add(second);
        // bug: a size in pixels that is right for two lines at 100% only
        if (Planted)
            tabs.SelectedIndexChanged += delegate { idle.Size = new Size(270, 40); };
        Put(first, new Label(), "Everything is copied.", 10, 14, 200, 20);
        idle = Put(second, new Label(), "Starts when the computer has been idle for ten minutes", 10, 14, 270, 40);

        // Writes its caption itself, and its controls come in OnLoad. Labels and tabs grow twice here, so it is not near them.
        old = Put(this, new GroupBox(), "Keep old copies", 490, 14, 150, 60);

        // Asks Windows for the menu font with a structure from before Windows Vista.
        StatusStrip status = new StatusStrip();
        status.Items.Add("Ready");
        Controls.Add(status);

        ResumeLayout(false);
        PerformLayout();
    }

    protected override void OnLoad(EventArgs e)
    {
        base.OnLoad(e);
        float s = CurrentAutoScaleDimensions.Width / 96f, f = Planted ? 1f : s;
        // The end of the text goes to a second line, below the end of the control.
        if (Planted)
            size.Size = new Size(126, (int)(20 * s));
        // bug: a control that is added after the form was scaled has to be scaled by hand
        Put(this, new Button(), "Back up now", (int)(340 * s), (int)(14 * f), (int)(84 * f), (int)(26 * f));

        // bug: the button stays where it was at 100% and covers the lower part of the caption
        Put(old, new Button(), "For a year", (int)(8 * s), (int)(18 * f), (int)(120 * s), (int)(26 * s));
        // Correct in both: the caption runs into a see-through label, which draws it once more behind itself.
        Label note = Put(old, new Label(), "", 105, 0, 30, 12);
        note.BackColor = Color.Transparent;
    }

#if PLANTED
    static readonly bool Planted = true;
#else
    static readonly bool Planted = false;
#endif

    // The size fits the screen at 150%, but not when somebody reckons with 150% twice.
#if UNAWARE
    static readonly bool Unaware = true;
#else
    static readonly bool Unaware = false;
#endif

    [STAThread]
    static void Main(string[] arguments)
    {
        Cross = arguments.Length == 1 && arguments[0] == "cross";
        Application.SetUnhandledExceptionMode(Cross ? UnhandledExceptionMode.CatchException : UnhandledExceptionMode.ThrowException);
        Application.ThreadException += delegate { };
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new SampleForm());
    }
}
