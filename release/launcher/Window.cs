// The installer's window: a wizard drawn whole, page by page, for mouse, keyboard and controller.
// Opened where the port is installed, the program starts the game and shows nothing.
//
//   UnleashedLegacy.exe                       plays, or installs when there is nothing to play
//   UnleashedLegacy.exe --install             the installer, installed or not
//   UnleashedLegacy.exe <disc> [folder]       the installer with these already chosen (a disc dropped on it)
//   UnleashedLegacy.exe --silent <disc> <folder> [language]    installs without a window
//   UnleashedLegacy.exe --page <n> <picture.png> [language]    draws a page to a file, for checking
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Drawing.Text;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("Unleashed Legacy")]
[assembly: AssemblyProduct("Unleashed Legacy")]
[assembly: AssemblyVersion("1.6.1.0")]
[assembly: AssemblyFileVersion("1.6.1.0")]

// The planet beside the text: day on one side and night on the other, broken in pieces.
sealed class Planet
{
    const int Wide = 1024, High = 512, Side = 440;
    readonly int[] day = new int[Wide * High], night = new int[Wide * High];
    readonly int[] where = new int[Side * Side];
    readonly byte[] lit = new byte[Side * Side], soft = new byte[Side * Side], rim = new byte[Side * Side];
    readonly int[] pixels = new int[Side * Side];
    public readonly Bitmap Picture = new Bitmap(Side, Side, PixelFormat.Format32bppPArgb);

    static double Chance(int x, int y, int z) { unchecked { uint h = (uint)x * 374761393u + (uint)y * 668265263u + (uint)z * 2246822519u; h = (h ^ h >> 13) * 1274126177u; return ((h ^ h >> 16) & 0xffffff) / 16777216.0; } }
    static double Smooth(double t) { return t * t * (3 - 2 * t); }
    static double Noise(double x, double y, double z)
    {
        int i = (int)Math.Floor(x), j = (int)Math.Floor(y), k = (int)Math.Floor(z);
        double u = Smooth(x - i), v = Smooth(y - j), w = Smooth(z - k), sum = 0;
        for (int c = 0; c < 8; c++) sum += Chance(i + (c & 1), j + (c >> 1 & 1), k + (c >> 2)) * ((c & 1) != 0 ? u : 1 - u) * ((c >> 1 & 1) != 0 ? v : 1 - v) * ((c >> 2) != 0 ? w : 1 - w);
        return sum;
    }
    static int Colour(double r, double g, double b) { return 255 << 24 | Byte(r) << 16 | Byte(g) << 8 | Byte(b); }
    static int Byte(double v) { return v < 0 ? 0 : v > 1 ? 255 : (int)(v * 255); }

    public Planet()
    {
        // Seven pieces: each place belongs to the nearest of seven points, and the cracks are where two are as near.
        double[,] centre = new double[7, 3];
        for (int i = 0; i < 7; i++)
        {
            double y = 1 - (i + 0.5) * 2 / 7, r = Math.Sqrt(1 - y * y), a = i * 2.39996 + 0.4;
            centre[i, 0] = Math.Cos(a) * r; centre[i, 1] = y; centre[i, 2] = Math.Sin(a) * r;
        }
        for (int t = 0; t < High; t++) for (int s = 0; s < Wide; s++)
        {
            double lat = Math.PI * (0.5 - (t + 0.5) / High), lon = 2 * Math.PI * s / Wide, x = Math.Cos(lat) * Math.Cos(lon), y = Math.Sin(lat), z = Math.Cos(lat) * Math.Sin(lon);
            double land = 0, size = 0.5, at = 1.7;
            for (int o = 0; o < 5; o++) { land += size * Noise(x * at + 7, y * at + 7, z * at + 7); size /= 2; at *= 2.1; }
            double wobble = 0.10 * (Noise(x * 6 + 20, y * 6 + 20, z * 6 + 20) - 0.5) + 0.05 * (Noise(x * 15 + 20, y * 15 + 20, z * 15 + 20) - 0.5), near = 9, next = 9;
            for (int i = 0; i < 7; i++)
            {
                double d = Math.Acos(Math.Max(-1, Math.Min(1, x * centre[i, 0] + y * centre[i, 1] + z * centre[i, 2])));
                if (d < near) { next = near; near = d; } else if (d < next) next = d;
            }
            double crack = next - near + wobble, cloud = Noise(x * 3 + 40, y * 6 + 40, z * 3 + 40) * 0.6 + Noise(x * 9 + 40, y * 14 + 40, z * 9 + 40) * 0.4;
            double r, g, b;
            if (land > 0.52) { double h = Math.Min(1, (land - 0.52) * 7); r = 0.20 + 0.42 * h; g = 0.58 - 0.06 * h; b = 0.20 + 0.10 * h; }
            else { double h = Math.Min(1, (0.52 - land) * 6); r = 0.14 - 0.08 * h; g = 0.56 - 0.26 * h; b = 0.88 - 0.16 * h; }
            if (Math.Abs(y) + 0.14 * (land - 0.5) + 0.05 * (cloud - 0.5) > 0.88) { r = 0.92; g = 0.96; b = 1; }
            double white = Math.Max(0, Math.Min(0.85, (cloud - 0.56) * 6));
            r += (1 - r) * white; g += (1 - g) * white; b += (1 - b) * white;
            double nr = r * 0.10 + 0.02, ng = g * 0.12 + 0.03, nb = b * 0.22 + 0.09;
            if (land > 0.53 && white < 0.2 && Chance(s / 3, t / 3, 9) > 0.93) { nr = 1; ng = 0.82; nb = 0.45; }  // Towns.
            if (crack < 0.075)
            {
                double deep = Math.Max(0, crack / 0.075), glow = 1 - deep;
                r = 0.16 + 0.35 * glow; g = 0.08 + 0.10 * glow; b = 0.20 + 0.42 * glow;
                nr = 0.30 + 0.70 * glow; ng = 0.06 + 0.42 * glow * glow; nb = 0.42 + 0.58 * glow;
            }
            day[t * Wide + s] = Colour(r, g, b); night[t * Wide + s] = Colour(nr, ng, nb);
        }
        double tilt = 0.35;
        for (int j = 0; j < Side; j++) for (int i = 0; i < Side; i++)
        {
            double x = (i + 0.5) / Side * 2 - 1, y = 1 - (j + 0.5) / Side * 2, scale = 1.02, r2 = (x * x + y * y) * scale * scale;
            int p = j * Side + i;
            where[p] = -1;
            if (r2 >= 1) continue;
            x *= scale; y *= scale;
            double z = Math.Sqrt(1 - r2), tx = x * Math.Cos(tilt) + y * Math.Sin(tilt), uy = y * Math.Cos(tilt) - x * Math.Sin(tilt), ty = uy * 0.92 + z * 0.39, tz = z * 0.92 - uy * 0.39;
            int t = Math.Min(High - 1, (int)((0.5 - Math.Asin(Math.Max(-1, Math.Min(1, ty))) / Math.PI) * High));
            int s = (int)((Math.Atan2(tx, tz) / (2 * Math.PI) + 1) * Wide) % Wide;
            where[p] = t * Wide + s;
            double light = -0.80 * x + 0.35 * y + 0.48 * z;
            lit[p] = (byte)(255 * Smooth(Math.Max(0, Math.Min(1, light * 1.7 + 0.28))));
            soft[p] = (byte)(255 * Math.Min(1, (1 - Math.Sqrt(r2)) * Side / 3));
            rim[p] = (byte)(200 * Math.Pow(1 - z, 3));
        }
    }
    public Bitmap Turned(double turn)
    {
        int shift = (int)(turn * Wide) % Wide;
        for (int p = 0; p < pixels.Length; p++)
        {
            int at = where[p];
            if (at < 0) { pixels[p] = 0; continue; }
            int s = (at % Wide + shift) % Wide, from = at - at % Wide + s, a = day[from], b = night[from], l = lit[p], c = soft[p], e = rim[p];
            int r = ((a >> 16 & 255) * l + (b >> 16 & 255) * (255 - l)) / 255, g = ((a >> 8 & 255) * l + (b >> 8 & 255) * (255 - l)) / 255, u = ((a & 255) * l + (b & 255) * (255 - l)) / 255;
            r = Math.Min(255, r + e * (l > 127 ? 110 : 90) / 255); g = Math.Min(255, g + e * (l > 127 ? 180 : 50) / 255); u = Math.Min(255, u + e);
            pixels[p] = c << 24 | r * c / 255 << 16 | g * c / 255 << 8 | u * c / 255;
        }
        BitmapData data = Picture.LockBits(new Rectangle(0, 0, Side, Side), ImageLockMode.WriteOnly, PixelFormat.Format32bppPArgb);
        Marshal.Copy(pixels, 0, data.Scan0, pixels.Length);
        Picture.UnlockBits(data);
        return Picture;
    }
}

sealed class InstallerWindow : Form
{
    enum Page { Language, Intro, Runtime, Select, Place, Working, Done, Failed }
    sealed class Key { public string Text; public RectangleF At; public Action Press; public bool Off; public float Lit; }

    const float Wide = 1280, High = 720;
    static readonly Color Deep = Color.FromArgb(7, 12, 30), Line = Color.FromArgb(70, 150, 255), Gold = Color.FromArgb(255, 196, 40), Ink = Color.FromArgb(236, 243, 255), Dim = Color.FromArgb(150, 172, 210),
        Good = Color.FromArgb(110, 230, 120), Bad = Color.FromArgb(255, 110, 100);
    readonly Installer installer;
    readonly string home = AppDomain.CurrentDomain.BaseDirectory;
    readonly Planet planet = new Planet();
    readonly Stopwatch clock = Stopwatch.StartNew();
    readonly System.Windows.Forms.Timer beat = new System.Windows.Forms.Timer { Interval = 15 };
    readonly List<Key> keys = new List<Key>();
    readonly Dictionary<string, Font> fonts = new Dictionary<string, Font>();
    Page page = Page.Language;
    int chosen;
    double pageSince, lastTick;
    string source = "", sourceState = "waiting", target, targetState, failure = "", failureDetail = "", note = "";
    float shownProgress;
    Thread worker;
    double workSince;
    bool playing;
    uint padBefore;
    public string InstalledAt;
    public bool Light { set { installer.Light = value; } }
    readonly Music music;
    static readonly RectangleF MusicAt = new RectangleF(56, High - 33, 240, 32);
    bool overMusic;

    public InstallerWindow(string kitFolder)
    {
        installer = new Installer(kitFolder);
        music = new Music(Path.Combine(kitFolder, "music.wav"));
        Shown += delegate { music.Start(); };
        Text = "Unleashed Legacy";
        try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
        SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
        StartPosition = FormStartPosition.CenterScreen;
        Rectangle screen = Screen.PrimaryScreen.WorkingArea;
        float fit = Math.Min(screen.Width * 0.72f / Wide, screen.Height * 0.80f / High);
        ClientSize = new Size((int)(Wide * fit), (int)(High * fit));
        MinimumSize = new Size(760, 460);
        BackColor = Deep;
        AllowDrop = true;
        KeyPreview = true;
        // Not beside the installer, whose folder people share, nor on the desktop or in Documents, which OneDrive uploads.
        target = Installer.Installed(home) ? home.TrimEnd('\\') : Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Games", "Unleashed Legacy");
        string system = System.Globalization.CultureInfo.CurrentUICulture.TwoLetterISOLanguageName;
        Words.Current = Array.IndexOf(Words.Codes, system) >= 0 ? system : "en";
        beat.Tick += delegate { Beat(); };
        Go(Page.Language);
        chosen = Math.Max(0, Array.IndexOf(Words.Codes, Words.Current));
        beat.Start();
    }

    // --- Pages.
    static string T(string key) { return Words.Say(key); }
    void Go(Page to)
    {
        if (to == Page.Select && Runtime.Missing(installer.Kit)) { to = Page.Runtime; runtimeState = "runtime_missing"; }
        bool again = page == Page.Runtime && to == Page.Select && source != "";
        if (to == Page.Place) targetState = Installer.CheckFolder(target);
        page = to; pageSince = clock.Elapsed.TotalSeconds; note = "";
        Lay();
        chosen = keys.Count - 1;
        while (chosen > 0 && keys[chosen].Off) chosen--;
        if (page == Page.Runtime && !runtimeBusy) chosen = 0;
        if (again) Take(source);  // Chosen before it could be read.
    }
    void Lay()
    {
        keys.Clear();
        const float row = 612, high = 54;
        switch (page)
        {
            case Page.Language:
                for (int i = 0; i < 6; i++)
                {
                    string code = Words.Codes[i];
                    Add(Words.Names[i], 590 + i % 2 * 300, 300 + i / 2 * 78, 280, 60, false, delegate { Words.Current = code; Go(Page.Intro); });
                }
                break;
            case Page.Intro:
                Add(T("back"), 590, row, 210, high, false, delegate { Go(Page.Language); });
                Add(T("next"), 960, row, 210, high, false, delegate { string wrong = Installer.CheckComputer(); if (wrong != null) Fail(wrong, ""); else Go(Page.Select); });
                break;
            case Page.Runtime:
                Add(T("runtime_get"), 590, 536, 285, high, runtimeBusy, GetRuntime);
                Add(T("runtime_page"), 885, 536, 285, high, runtimeBusy, delegate { try { Process.Start(Runtime.Page); } catch (Exception) { } });
                Add(T("back"), 590, row, 210, high, runtimeBusy, delegate { Go(Page.Intro); });
                Add(T("next"), 960, row, 210, high, true, delegate { });
                break;
            case Page.Select:
                Add(T("add_file"), 590, 536, 285, high, sourceState == "reading", PickFile);
                Add(T("add_folder"), 885, 536, 285, high, sourceState == "reading", PickSourceFolder);
                Add(T("back"), 590, row, 210, high, false, delegate { Go(Page.Intro); });
                Add(T("next"), 960, row, 210, high, sourceState != "good", delegate { Go(Page.Place); });
                break;
            case Page.Place:
                Add(T("change"), 590, 536, 285, high, false, PickTarget);
                Add(T(installer.Light ? "light_on" : "light_off"), 885, 536, 285, high, false, delegate { installer.Light = !installer.Light; Relay(); });
                Add(T("back"), 590, row, 210, high, false, delegate { Go(Page.Select); });
                Add(T("install"), 960, row, 210, high, targetState != null, Install);
                break;
            case Page.Working:
                Add(T("cancel"), 960, row, 210, high, installer.Cancelled, delegate { ThreadPool.QueueUserWorkItem(delegate { installer.Cancel(); }); keys[0].Off = true; });
                break;
            case Page.Done:
                Add(T("shortcut"), 590, 536, 320, high, false, MakeShortcut);
                Add(T("exit"), 590, row, 210, high, false, Close);
                Add(T("play"), 960, row, 210, high, false, delegate { InstalledAt = target; playing = true; Close(); });
                break;
            case Page.Failed:
                Add(T("see_log"), 590, 536, 320, high, installer.LogPath == "", delegate { try { Process.Start("notepad.exe", "\"" + installer.LogPath + "\""); } catch { } });
                Add(T("exit"), 590, row, 210, high, false, Close);
                Add(T("retry"), 960, row, 210, high, false, delegate { installer.Progress = 0; installer.Cancelled = false; Go(source == "" ? Page.Intro : Page.Select); });
                break;
        }
    }
    void Add(string text, float x, float y, float w, float h, bool off, Action press) { keys.Add(new Key { Text = text, At = new RectangleF(x, y, w, h), Off = off, Press = press }); }
    void Relay() { int was = chosen; Lay(); chosen = Math.Min(was, keys.Count - 1); if (keys[chosen].Off || page == Page.Select && sourceState == "good") chosen = keys.Count - 1; while (chosen > 0 && keys[chosen].Off) chosen--; }
    void Fail(string key, string detail) { failure = key; failureDetail = detail; Go(Page.Failed); }

    // Without Visual C++ the disc can't be read, so the install stops at its page until it is there.
    string runtimeState = "runtime_missing";
    int runtimeDone;
    bool runtimeBusy;
    void GetRuntime()
    {
        if (runtimeBusy) return;
        runtimeBusy = true; runtimeState = "runtime_downloading"; runtimeDone = 0; Lay();
        ThreadPool.QueueUserWorkItem(delegate
        {
            string wrong = Runtime.Install(installer.Kit, delegate(string state, int done) { runtimeState = state; runtimeDone = done; });
            try { BeginInvoke((Action)delegate { runtimeBusy = false; runtimeState = wrong ?? "runtime_missing"; if (page != Page.Runtime) return; if (wrong == null) Go(Page.Select); else Lay(); FlashWindow(Handle, true); }); } catch (InvalidOperationException) { }
        });
    }
    // Back from installing it by hand.
    protected override void OnActivated(EventArgs e) { base.OnActivated(e); if (page == Page.Runtime && !runtimeBusy && !Runtime.Missing(installer.Kit)) Go(Page.Select); }
    void PickFile()
    {
        using (var pick = new OpenFileDialog { Title = T("game"), Filter = "Wii (*.iso, *.rvz, *.wbfs, *.wia, *.gcz, *.ciso)|*.iso;*.rvz;*.wbfs;*.wia;*.gcz;*.ciso|*.*|*.*" })
            if (pick.ShowDialog(this) == DialogResult.OK) Take(pick.FileName);
    }
    void PickSourceFolder() { string found = PickFolder(T("game"), null); if (found != null) Take(found); }
    void PickTarget()
    {
        string found = PickFolder(T("folder"), target);
        if (found == null) return;
        target = found; targetState = Installer.CheckFolder(target);
        Relay();
    }
    string PickFolder(string title, string from) { return FolderDialog.Show(Handle, title, from); }
    public void Aim(string folder) { target = Path.GetFullPath(folder); }
    public void Take(string path)
    {
        source = path; sourceState = "reading"; Relay();
        ThreadPool.QueueUserWorkItem(delegate
        {
            string wrong = installer.Examine(path);
            try { BeginInvoke((Action)delegate { if (source != path) return; sourceState = wrong ?? "good"; if (page == Page.Select) Relay(); }); } catch (InvalidOperationException) { }
        });
    }
    void Install()
    {
        installer.Progress = 0; installer.Cancelled = false; shownProgress = 0;
        workSince = clock.Elapsed.TotalSeconds;
        Go(Page.Working);
        string language = Words.Current;
        worker = new Thread(delegate()
        {
            string wrong = null, detail = "";
            try { installer.Run(source, target, language); }
            catch (InstallError e) { wrong = e.Key; detail = e.Message; }
            catch (Exception e) { wrong = "failed"; detail = e.Message; }
            if (installer.Cancelled) { wrong = "cancelled"; detail = ""; }
            BeginInvoke((Action)delegate { worker = null; if (closing) { Close(); return; } if (wrong == null) Go(Page.Done); else Fail(wrong, detail); FlashWindow(Handle, true); });
        }) { IsBackground = true };
        worker.Start();
    }
    void MakeShortcut()
    {
        try
        {
            Type type = Type.GetTypeFromProgID("WScript.Shell");
            object shell = Activator.CreateInstance(type);
            string at = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), "Unleashed Legacy.lnk"), program = Path.Combine(target, Path.GetFileName(Application.ExecutablePath));
            object link = type.InvokeMember("CreateShortcut", BindingFlags.InvokeMethod, null, shell, new object[] { at });
            Type kind = link.GetType();
            kind.InvokeMember("TargetPath", BindingFlags.SetProperty, null, link, new object[] { program });
            kind.InvokeMember("WorkingDirectory", BindingFlags.SetProperty, null, link, new object[] { target });
            kind.InvokeMember("Save", BindingFlags.InvokeMethod, null, link, null);
            note = T("shortcut_made");
        }
        catch (Exception e) { note = e.Message; }
    }

    // --- Input.
    float Fit { get { return Math.Min(ClientSize.Width / Wide, ClientSize.Height / High); } }
    PointF There(Point p) { float f = Fit; return new PointF((p.X - (ClientSize.Width - Wide * f) / 2) / f, (p.Y - (ClientSize.Height - High * f) / 2) / f); }
    protected override void OnMouseMove(MouseEventArgs e)
    {
        PointF at = There(e.Location);
        bool on = false;
        for (int i = 0; i < keys.Count; i++) if (keys[i].At.Contains(at) && !keys[i].Off) { chosen = i; on = true; }
        overMusic = MusicAt.Contains(at);
        Cursor = on || overMusic ? Cursors.Hand : Cursors.Default;
    }
    protected override void OnMouseDown(MouseEventArgs e)
    {
        if (e.Button != MouseButtons.Left) return;
        PointF at = There(e.Location);
        if (MusicAt.Contains(at)) { music.Off = !music.Off; return; }
        for (int i = 0; i < keys.Count; i++) if (keys[i].At.Contains(at)) { Press(i); return; }
    }
    void Press(int i) { if (i >= 0 && i < keys.Count && !keys[i].Off) keys[i].Press(); }
    void Step(int dx, int dy)
    {
        if (chosen < 0 || chosen >= keys.Count) return;
        RectangleF from = keys[chosen].At;
        float best = 1e9f; int to = -1;
        for (int i = 0; i < keys.Count; i++)
        {
            if (i == chosen || keys[i].Off) continue;
            float x = keys[i].At.X + keys[i].At.Width / 2 - from.X - from.Width / 2, y = keys[i].At.Y - from.Y, along = x * dx + y * dy, off = Math.Abs(x * dy) + Math.Abs(y * dx);
            if (along > 10 && along + off * 2 < best && (dy != 0 || off < 10)) { best = along + off * 2; to = i; }
        }
        if (to >= 0) chosen = to;
    }
    void Back()
    {
        if (page == Page.Intro) Go(Page.Language);
        else if (page == Page.Runtime) { if (!runtimeBusy) Go(Page.Intro); }
        else if (page == Page.Select) Go(Page.Intro);
        else if (page == Page.Place) Go(Page.Select);
    }
    protected override bool ProcessCmdKey(ref Message m, Keys key)
    {
        switch (key)
        {
            case Keys.Left: Step(-1, 0); return true;
            case Keys.Right: Step(1, 0); return true;
            case Keys.Up: Step(0, -1); return true;
            case Keys.Down: Step(0, 1); return true;
            case Keys.Tab: for (int i = 1; i <= keys.Count; i++) if (!keys[(chosen + i) % keys.Count].Off) { chosen = (chosen + i) % keys.Count; break; } return true;
            case Keys.Enter: case Keys.Space: Press(chosen); return true;
            case Keys.Escape: Back(); return true;
            case Keys.M: music.Off = !music.Off; return true;
        }
        return base.ProcessCmdKey(ref m, key);
    }
    void Controller()
    {
        uint now = 0;
        try
        {
            for (uint i = 0; i < 4; i++)
            {
                PadState s;
                if (XInputGetState(i, out s) != 0) continue;
                now |= s.Buttons;
                if (s.LX < -16000) now |= 4; if (s.LX > 16000) now |= 8; if (s.LY > 16000) now |= 1; if (s.LY < -16000) now |= 2;
            }
        }
        catch (DllNotFoundException) { noPad = true; return; }
        uint fresh = now & ~padBefore;
        padBefore = now;
        if (Form.ActiveForm != this) return;
        if ((fresh & 1) != 0) Step(0, -1); if ((fresh & 2) != 0) Step(0, 1); if ((fresh & 4) != 0) Step(-1, 0); if ((fresh & 8) != 0) Step(1, 0);
        if ((fresh & 0x1000) != 0) Press(chosen); else if ((fresh & 0x2000) != 0) Back(); else if ((fresh & 0x8000) != 0) music.Off = !music.Off;
    }
    bool noPad, closing;
    int beats;
    protected override void OnDragEnter(DragEventArgs e) { if (page <= Page.Select && e.Data.GetDataPresent(DataFormats.FileDrop)) e.Effect = DragDropEffects.Copy; }
    protected override void OnDragDrop(DragEventArgs e)
    {
        var files = e.Data.GetData(DataFormats.FileDrop) as string[];
        if (files == null || files.Length == 0) return;
        if (runtimeBusy) return;
        if (page != Page.Select) Go(Page.Select);
        Take(files[0]);
    }
    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (worker != null && worker.IsAlive) { e.Cancel = true; closing = true; ThreadPool.QueueUserWorkItem(delegate { installer.Cancel(); }); if (keys.Count > 0) keys[0].Off = true; return; }
        base.OnFormClosing(e);
    }
    protected override void OnFormClosed(FormClosedEventArgs e) { Hide(); music.Stop(); base.OnFormClosed(e); }
    public bool Playing { get { return playing; } }

    // --- Drawing.
    void Beat()
    {
        // Looking for controllers that aren't there is slow: not each time.
        if (!noPad && (padBefore != 0 || ++beats % 3 == 0)) Controller();
        if (WindowState != FormWindowState.Minimized) Invalidate();
    }
    Font Letter(string family, float size, FontStyle style)
    {
        if (Words.Current == "ja" && family != "Consolas") family = "Yu Gothic UI";
        string name = family + size + style;
        Font found;
        if (!fonts.TryGetValue(name, out found)) fonts[name] = found = new Font(family, size, style, GraphicsUnit.Pixel);
        return found;
    }
    static float Ease(double t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return (float)(1 - Math.Pow(1 - t, 3)); }
    static Color Fade(Color c, float a) { return Color.FromArgb((int)(c.A * Math.Max(0, Math.Min(1, a))), c); }
    static GraphicsPath Slanted(RectangleF r, float slant)
    {
        var p = new GraphicsPath();
        p.AddPolygon(new[] { new PointF(r.X + slant, r.Y), new PointF(r.Right, r.Y), new PointF(r.Right - slant, r.Bottom), new PointF(r.X, r.Bottom) });
        return p;
    }
    void Write(Graphics g, string text, Font font, Color colour, RectangleF at, StringAlignment across, StringAlignment down)
    {
        using (var format = new StringFormat { Alignment = across, LineAlignment = down, Trimming = StringTrimming.EllipsisCharacter })
        using (var brush = new SolidBrush(colour)) g.DrawString(text, font, brush, at, format);
    }
    // As large as fits in its box.
    void WriteFitted(Graphics g, string text, string family, float size, FontStyle style, Color colour, RectangleF at, StringAlignment across)
    {
        while (size > 11 && g.MeasureString(text, Letter(family, size, style)).Width > at.Width) size -= 1;
        using (var format = new StringFormat { Alignment = across, LineAlignment = StringAlignment.Center, FormatFlags = StringFormatFlags.NoWrap })
        using (var brush = new SolidBrush(colour)) g.DrawString(text, Letter(family, size, style), brush, at, format);
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        float f = Fit;
        e.Graphics.TranslateTransform((ClientSize.Width - Wide * f) / 2, (ClientSize.Height - High * f) / 2);
        e.Graphics.ScaleTransform(f, f);
        Draw(e.Graphics, clock.Elapsed.TotalSeconds);
    }
    void Draw(Graphics g, double now)
    {
        float step = (float)Math.Min(0.1, now - lastTick);
        lastTick = now;
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
        g.InterpolationMode = InterpolationMode.HighQualityBilinear;
        float left = -(ClientSize.Width / Fit - Wide) / 2 - 2, top = -(ClientSize.Height / Fit - High) / 2 - 2, all = Wide - left * 2, tall = High - top * 2;

        // The sky: day turning into night, with lines that drift.
        using (var sky = new LinearGradientBrush(new RectangleF(left, top, all, tall), Color.FromArgb(18, 62, 140), Color.FromArgb(22, 10, 48), 18f)) g.FillRectangle(sky, left, top, all, tall);
        using (var veil = new SolidBrush(Color.FromArgb(120, Deep))) g.FillRectangle(veil, left, top, all, tall);
        float drift = (float)(now * 14 % 46);
        using (var pen = new Pen(Color.FromArgb(13, 160, 200, 255), 15))
            for (float x = left - tall + drift - 46; x < Wide - left; x += 46) g.DrawLine(pen, x, High - top, x + tall * 0.6f, top);

        float arrive = Ease(now / 0.7), turn = Ease((now - pageSince) / 0.35);
        // The planet and its ring of light.
        RectangleF ball = new RectangleF(60 - 60 * (1 - arrive), 138, 440, 440);
        using (var path = new GraphicsPath())
        {
            path.AddEllipse(ball.X - 70, ball.Y - 70, ball.Width + 140, ball.Height + 140);
            using (var glow = new PathGradientBrush(path) { CenterColor = Color.FromArgb((int)(150 * arrive), 70, 150, 255), SurroundColors = new[] { Color.FromArgb(0, 40, 90, 255) }, FocusScales = new PointF(0.6f, 0.6f) }) g.FillPath(glow, path);
        }
        g.DrawImage(planet.Turned(now * (page == Page.Working ? 0.09 : 0.03)), ball);
        for (int i = 0; i < 3; i++)
        {
            RectangleF o = RectangleF.Inflate(ball, 22 + i * 16, 22 + i * 16);
            float from = (float)(now * (i == 1 ? -34 : 22 + i * 9)) + i * 120;
            using (var pen = new Pen(i == 1 ? Fade(Gold, 0.85f * arrive) : Fade(Line, (0.75f - i * 0.15f) * arrive), i == 1 ? 3.5f : 6 - i * 1.5f)) { g.DrawArc(pen, o, from, 78); g.DrawArc(pen, o, from + 180, i == 1 ? 26 : 78); }
        }

        // Bars above and below, with the page's name.
        float bar = 84 * arrive;
        using (var dark = new SolidBrush(Color.FromArgb(215, 4, 8, 22)))
        {
            g.FillRectangle(dark, left, top, all, bar - top);
            g.FillRectangle(dark, left, High - 34 * arrive, all, 34 * arrive - top);
        }
        using (var pen = new Pen(Line, 3)) { g.DrawLine(pen, left, bar, Wide - left, bar); g.DrawLine(pen, left, High - 34 * arrive, Wide - left, High - 34 * arrive); }
        using (var pen = new Pen(Gold, 3)) g.DrawLine(pen, left, bar + 5, 60 + 330 * arrive, bar + 5);
        float a0 = (float)(now * 90 % 360);
        using (var pen = new Pen(Gold, 7)) g.DrawArc(pen, 58, bar - 64, 42, 42, a0, 290);
        Write(g, T(page == Page.Working ? "installing" : "installer"), Letter("Segoe UI Black", 38, FontStyle.Italic), Ink, new RectangleF(116, bar - 78, 900, 72), StringAlignment.Near, StringAlignment.Center);
        Write(g, "UNLEASHED LEGACY", Letter("Segoe UI Black", 20, FontStyle.Italic), Dim, new RectangleF(860, bar - 78, 360, 72), StringAlignment.Far, StringAlignment.Center);
        Write(g, "v" + Installer.Version, Letter("Segoe UI", 15, FontStyle.Regular), Dim, new RectangleF(860, High - 32, 360, 30), StringAlignment.Far, StringAlignment.Center);

        DrawMusic(g, now, arrive);

        // The panel.
        float away = 26 * (1 - turn);
        RectangleF panel = new RectangleF(566, 122, 634, 474);
        if (page == Page.Language) panel.Height = 420;
        using (var path = Slanted(new RectangleF(panel.X + 24 * (1 - arrive), panel.Y, panel.Width, panel.Height), 0))
        using (var fill = new LinearGradientBrush(panel, Color.FromArgb(205, 12, 26, 62), Color.FromArgb(205, 8, 12, 34), 90f))
        using (var pen = new Pen(Color.FromArgb(150, Line), 2)) { g.FillPath(fill, path); g.DrawPath(pen, path); }
        using (var pen = new Pen(Gold, 5)) { g.DrawLines(pen, new[] { new PointF(panel.X, panel.Y + 34), new PointF(panel.X, panel.Y), new PointF(panel.X + 34, panel.Y) }); g.DrawLines(pen, new[] { new PointF(panel.Right, panel.Bottom - 34), new PointF(panel.Right, panel.Bottom), new PointF(panel.Right - 34, panel.Bottom) }); }
        RectangleF text = new RectangleF(panel.X + 26 + away, panel.Y + 22, panel.Width - 52, 300);
        Color ink = Fade(Ink, turn);
        Font body = Letter("Segoe UI", 23, FontStyle.Regular);
        switch (page)
        {
            case Page.Language: Write(g, T("language"), body, ink, text, StringAlignment.Near, StringAlignment.Near); break;
            case Page.Intro: text.Height = 440; Write(g, T("intro"), body, ink, text, StringAlignment.Near, StringAlignment.Near); break;
            case Page.Runtime:
                Write(g, T("runtime"), body, ink, text, StringAlignment.Near, StringAlignment.Near);
                Slot(g, 416, T("runtime_title"), "Microsoft Visual C++ v14 (x64)", string.Format(T(runtimeState), runtimeDone), runtimeBusy ? Dim : Bad, turn, now);
                break;
            case Page.Select:
                Write(g, T("select"), body, ink, text, StringAlignment.Near, StringAlignment.Near);
                Slot(g, 416, T("game"), source == "" ? T("waiting") : Path.GetFileName(source.TrimEnd('\\')), source == "" ? "" : T(sourceState), sourceState == "good" ? Good : sourceState == "reading" ? Dim : Bad, turn, now);
                break;
            case Page.Place:
                Write(g, T("place"), body, ink, text, StringAlignment.Near, StringAlignment.Near);
                Slot(g, 312, T("folder"), target, targetState == null ? "" : T(targetState), Bad, turn, now);
                WriteFitted(g, string.Format(T("space"), (Installer.NeededBytes / 1e9).ToString("0.0"), (Installer.FreeBytes(target) / 1e9).ToString("0.0")), "Segoe UI", 18, FontStyle.Regular, Fade(Dim, turn), new RectangleF(592, 420, 580, 28), StringAlignment.Near);
                Write(g, T(installer.Light ? "light_is" : "light_isnt"), Letter("Segoe UI", 18, FontStyle.Regular), Fade(installer.Light ? Gold : Dim, turn), new RectangleF(590, 454, 582, 78), StringAlignment.Near, StringAlignment.Center);
                break;
            case Page.Working: DrawWork(g, now, step, turn, body); break;
            case Page.Done:
                text.Height = 380; Write(g, T("done"), body, ink, text, StringAlignment.Near, StringAlignment.Near);
                if (note != "") Write(g, note, Letter("Segoe UI", 18, FontStyle.Regular), Fade(Good, turn), new RectangleF(592, 486, 580, 40), StringAlignment.Near, StringAlignment.Center);
                break;
            case Page.Failed:
                text.Height = 380;
                Write(g, failure == "cancelled" || failure == "failed" ? T(failure) : T("failed") + "\n\n" + T(failure), body, ink, text, StringAlignment.Near, StringAlignment.Near);
                if (failureDetail != "") Write(g, failureDetail, Letter("Consolas", 15, FontStyle.Regular), Fade(Dim, turn), new RectangleF(592, 380, 580, 130), StringAlignment.Near, StringAlignment.Near);
                break;
        }
        for (int i = 0; i < keys.Count; i++) DrawKey(g, keys[i], i == chosen, step, turn, now);
    }
    // Below, on the left: whether there is music, and the key that changes it.
    void DrawMusic(Graphics g, double now, float arrive)
    {
        float middle = MusicAt.Y + MusicAt.Height / 2;
        Color colour = Fade(overMusic ? Color.White : music.Off ? Dim : Gold, arrive);
        for (int i = 0; i < 4; i++)
        {
            float tall = music.Off ? 3 : 5 + 13 * (float)Math.Abs(Math.Sin(now * (3.1 + i * 0.9) + i * 1.7));
            using (var fill = new SolidBrush(colour)) g.FillRectangle(fill, MusicAt.X + 6 + i * 6, middle + 9 - tall, 4, tall);
        }
        WriteFitted(g, T(music.Off ? "music_off" : "music_on") + "  [M]", "Segoe UI Semibold", 15, FontStyle.Regular, Fade(overMusic ? Color.White : Dim, arrive), new RectangleF(MusicAt.X + 38, MusicAt.Y, 200, MusicAt.Height), StringAlignment.Near);
    }
    void Slot(Graphics g, float y, string title, string value, string state, Color colour, float turn, double now)
    {
        RectangleF r = new RectangleF(592, y, 578, 104);
        using (var fill = new SolidBrush(Fade(Color.FromArgb(170, 3, 8, 24), turn))) g.FillRectangle(fill, r);
        using (var pen = new Pen(Fade(state == T("good") ? Good : Line, 0.7f * turn), 2)) g.DrawRectangle(pen, r.X, r.Y, r.Width, r.Height);
        using (var fill = new SolidBrush(Fade(Color.FromArgb(120, Line), turn))) g.FillRectangle(fill, r.X, r.Y, r.Width, 32);
        WriteFitted(g, title, "Segoe UI Semibold", 17, FontStyle.Regular, Fade(Ink, turn), new RectangleF(r.X + 12, r.Y, 330, 32), StringAlignment.Near);
        WriteFitted(g, state, "Segoe UI Semibold", 18, FontStyle.Regular, Fade(colour, turn), new RectangleF(r.X + 12, r.Y + 68, r.Width - 24, 30), StringAlignment.Near);
        // A long path keeps its end.
        Font font = Letter("Segoe UI", 19, FontStyle.Regular);
        if (g.MeasureString(value, font).Width > r.Width - 24)
        {
            int cut = 1;
            while (cut < value.Length && g.MeasureString("…" + value.Substring(cut), font).Width > r.Width - 24) cut++;
            value = "…" + value.Substring(cut);
        }
        using (var brush = new SolidBrush(Fade(Ink, turn))) g.DrawString(value, font, brush, r.X + 12, r.Y + (state == "" ? 52 : 38));
    }
    void DrawWork(Graphics g, double now, float step, float turn, Font body)
    {
        shownProgress += ((float)installer.Progress - shownProgress) * Math.Min(1, step * 5);
        string[] steps = { "step_extract", "step_check", "step_translate", "step_compile", "step_place" };
        int current = Array.IndexOf(steps, installer.Step);
        for (int i = 0; i < steps.Length; i++)
        {
            float y = 150 + i * 46;
            RectangleF mark = new RectangleF(596, y + 7, 22, 22);
            if (i < current) { using (var pen = new Pen(Fade(Good, turn), 4)) g.DrawLines(pen, new[] { new PointF(mark.X + 2, mark.Y + 12), new PointF(mark.X + 9, mark.Y + 19), new PointF(mark.X + 21, mark.Y + 3) }); }
            else if (i == current) { using (var pen = new Pen(Fade(Gold, turn), 4)) g.DrawArc(pen, mark, (float)(now * 260 % 360), 270); }
            else { using (var pen = new Pen(Fade(Dim, turn * 0.5f), 2)) g.DrawEllipse(pen, RectangleF.Inflate(mark, -3, -3)); }
            WriteFitted(g, T(steps[i]), i == current ? "Segoe UI Semibold" : "Segoe UI", 22, FontStyle.Regular, Fade(i == current ? Ink : Dim, turn), new RectangleF(634, y, 540, 36), StringAlignment.Near);
        }
        RectangleF bar = new RectangleF(592, 440, 578, 36);
        using (var path = Slanted(bar, 12)) using (var fill = new SolidBrush(Fade(Color.FromArgb(200, 3, 8, 24), turn))) using (var pen = new Pen(Fade(Line, turn), 2)) { g.FillPath(fill, path); g.DrawPath(pen, path); }
        float w = (bar.Width - 8) * Math.Max(0.04f, Math.Min(1, shownProgress));
        RectangleF done = new RectangleF(bar.X + 4, bar.Y + 4, w, bar.Height - 8);
        using (var path = Slanted(done, 9)) using (var fill = new LinearGradientBrush(new RectangleF(bar.X, bar.Y, bar.Width, bar.Height), Color.FromArgb(40, 120, 255), Gold, 0f))
        {
            g.FillPath(fill, path);
            GraphicsState kept = g.Save();
            g.SetClip(path, CombineMode.Intersect);
            using (var pen = new Pen(Color.FromArgb(45, 255, 255, 255), 12)) for (float x = bar.X - 60 + (float)(now * 60 % 34); x < done.Right + 40; x += 34) g.DrawLine(pen, x, bar.Bottom, x + 24, bar.Y);
            g.Restore(kept);
        }
        TimeSpan spent = TimeSpan.FromSeconds(now - workSince);
        Write(g, (int)(shownProgress * 100 + 0.5f) + " %", Letter("Segoe UI Black", 30, FontStyle.Italic), Fade(Ink, turn), new RectangleF(592, 392, 300, 44), StringAlignment.Near, StringAlignment.Center);
        Write(g, (int)spent.TotalMinutes + ":" + spent.Seconds.ToString("00"), Letter("Segoe UI Semibold", 22, FontStyle.Regular), Fade(Dim, turn), new RectangleF(870, 392, 300, 44), StringAlignment.Far, StringAlignment.Center);
        Write(g, T(installer.Light ? "step_wait_light" : "step_wait"), Letter("Segoe UI", 18, FontStyle.Regular), Fade(Dim, turn), new RectangleF(590, 494, 582, 60), StringAlignment.Near, StringAlignment.Near);
    }
    void DrawKey(Graphics g, Key key, bool on, float step, float turn, double now)
    {
        on &= !key.Off;
        key.Lit += ((on ? 1 : 0) - key.Lit) * Math.Min(1, step * 14);
        float alpha = turn * (key.Off ? 0.35f : 1);
        RectangleF r = RectangleF.Inflate(key.At, key.Lit * 4, key.Lit * 2);
        using (var path = Slanted(r, 14))
        {
            using (var fill = new LinearGradientBrush(RectangleF.Inflate(r, 1, 1), Fade(Color.FromArgb(230, 30, 66, 140), alpha), Fade(Color.FromArgb(230, 12, 28, 72), alpha), 90f)) g.FillPath(fill, path);
            if (key.Lit > 0.02f)
                using (var fill = new LinearGradientBrush(RectangleF.Inflate(r, 1, 1), Fade(Color.FromArgb(255, 218, 70), key.Lit * alpha), Fade(Color.FromArgb(245, 150, 20), key.Lit * alpha), 90f)) g.FillPath(fill, path);
            float pulse = on ? 0.7f + 0.3f * (float)Math.Sin(now * 5) : 0.8f;
            using (var pen = new Pen(Fade(on ? Color.White : Line, alpha * pulse), on ? 3 : 2)) g.DrawPath(pen, path);
        }
        Color letter = Color.FromArgb((int)(236 + (30 - 236) * key.Lit), (int)(243 + (18 - 243) * key.Lit), (int)(255 + (0 - 255) * key.Lit));
        WriteFitted(g, key.Text, "Segoe UI Black", 20, FontStyle.Italic, Fade(letter, alpha), RectangleF.Inflate(r, -18, 0), StringAlignment.Center);
    }

    // One page as it looks once still, for checking.
    public void Snapshot(int number, string path)
    {
        beat.Stop();
        source = @"D:\Juegos\Sonic Unleashed.iso"; sourceState = "good"; target = @"C:\Juegos\Unleashed Legacy";
        Go((Page)number);
        targetState = null; Lay();
        installer.Step = "step_compile"; installer.Progress = shownProgress = 0.71f; failure = "bad_contents"; failureDetail = @"files\moduleA.rso isn't the one the port was made for"; workSince = -83;
        for (int i = 0; i < keys.Count; i++) keys[i].Lit = i == chosen ? 1 : 0;
        ClientSize = new Size(1280, 720);
        using (var picture = new Bitmap(1280, 720)) { using (Graphics g = Graphics.FromImage(picture)) { pageSince = 0; Draw(g, 9.5); } picture.Save(path, ImageFormat.Png); }
    }

    [StructLayout(LayoutKind.Sequential)] struct PadState { public uint Packet; public ushort Buttons; public byte LT, RT; public short LX, LY, RX, RY; }
    [DllImport("xinput1_4.dll")] static extern uint XInputGetState(uint user, out PadState state);
    [DllImport("user32.dll")] static extern bool FlashWindow(IntPtr window, bool invert);
}

// Windows' own folder picker, the one with an address bar.
static class FolderDialog
{
    public static string Show(IntPtr owner, string title, string from)
    {
        var dialog = (IFileDialog)new FileOpenDialog();
        uint options;
        dialog.GetOptions(out options);
        dialog.SetOptions(options | 0x20 | 0x40);  // Folders, on a disk.
        dialog.SetTitle(title);
        IShellItem item;
        Guid kind = typeof(IShellItem).GUID;
        if (from != null && Directory.Exists(from) && SHCreateItemFromParsingName(from, IntPtr.Zero, ref kind, out item) == 0) dialog.SetFolder(item);
        if (dialog.Show(owner) != 0) return null;
        dialog.GetResult(out item);
        string path;
        item.GetDisplayName(0x80058000, out path);
        return path;
    }
    [DllImport("shell32.dll", CharSet = CharSet.Unicode)] static extern int SHCreateItemFromParsingName(string path, IntPtr context, ref Guid kind, out IShellItem item);
    [ComImport, Guid("DC1C5A9C-E88A-4dde-A5A1-60F82A20AEF7")] class FileOpenDialog { }
    [ComImport, Guid("43826D1E-E718-42EE-BC55-A1E261C37BFE"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IShellItem
    {
        void BindToHandler(IntPtr context, ref Guid handler, ref Guid kind, out IntPtr result); void GetParent(out IShellItem item);
        void GetDisplayName(uint form, [MarshalAs(UnmanagedType.LPWStr)] out string name); void GetAttributes(uint mask, out uint attributes); void Compare(IShellItem item, uint hint, out int order);
    }
    [ComImport, Guid("42f85136-db7e-439c-85f1-e4075d135fc8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IFileDialog
    {
        [PreserveSig] int Show(IntPtr owner);
        void SetFileTypes(uint count, IntPtr types); void SetFileTypeIndex(uint index); void GetFileTypeIndex(out uint index); void Advise(IntPtr events, out uint cookie); void Unadvise(uint cookie);
        void SetOptions(uint options); void GetOptions(out uint options); void SetDefaultFolder(IShellItem item); void SetFolder(IShellItem item); void GetFolder(out IShellItem item); void GetCurrentSelection(out IShellItem item);
        void SetFileName([MarshalAs(UnmanagedType.LPWStr)] string name); void GetFileName([MarshalAs(UnmanagedType.LPWStr)] out string name); void SetTitle([MarshalAs(UnmanagedType.LPWStr)] string title);
        void SetOkButtonLabel([MarshalAs(UnmanagedType.LPWStr)] string text); void SetFileNameLabel([MarshalAs(UnmanagedType.LPWStr)] string text); void GetResult(out IShellItem item);
    }
}

static class Program
{
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();

    [STAThread]
    static int Main(string[] words)
    {
        SetProcessDPIAware();
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        string home = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\'), kit = Path.Combine(home, "kit"), first = words.Length > 0 ? words[0] : "";
        if (first == "--silent" && words.Length >= 3)
        {
            var installer = new Installer(kit);
            if (words.Length > 4) installer.Light = words[4] == "light";
            string wrong = Installer.CheckComputer() ?? installer.Examine(words[1]) ?? Installer.CheckFolder(words[2]);
            if (wrong != null) { Words.Current = "en"; Console.Error.WriteLine(Words.Say(wrong)); return 2; }
            try { installer.Run(words[1], words[2], words.Length > 3 ? words[3] : "en"); return 0; } catch (Exception e) { Console.Error.WriteLine(e.Message); return 1; }
        }
        if (first == "--page" && words.Length >= 3)
        {
            using (var window = new InstallerWindow(kit)) { if (words.Length > 3) Words.Current = words[3]; if (words.Length > 4) window.Light = words[4] == "light"; window.Snapshot(int.Parse(words[1]), words[2]); }
            return 0;
        }
        bool given = first != "" && !first.StartsWith("--") && (File.Exists(first) || Directory.Exists(first));
        if (Installer.Installed(home) && first != "--install" && !given) return Play(home);
        if (!Installer.HasKit(home))
        {
            string system = System.Globalization.CultureInfo.CurrentUICulture.TwoLetterISOLanguageName;
            Words.Current = system;
            MessageBox.Show(Words.Say("no_tools"), "Unleashed Legacy", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
        using (var window = new InstallerWindow(kit))
        {
            if (given) window.Shown += delegate { window.Take(Path.GetFullPath(first)); if (words.Length > 1) window.Aim(words[1]); };
            Application.Run(window);
            return window.Playing ? Play(window.InstalledAt) : 0;
        }
    }

    static int Play(string folder)
    {
        bool only;
        string name = "UnleashedLegacy-" + folder.ToLowerInvariant().Replace('\\', '/').GetHashCode();
        using (var one = new Mutex(true, name, out only))
        {
            if (!only) return 0;  // Already being played.
            int code;
            try { code = Installer.Play(folder, null); }
            catch (Exception e) { code = -1; MessageBox.Show(e.Message, "Unleashed Legacy", MessageBoxButtons.OK, MessageBoxIcon.Error); return code; }
            if (code != 0)
            {
                one.ReleaseMutex();
                Words.Current = Installer.LanguageOf(folder);
                MessageBox.Show(Words.Say("game_failed") + "\n\n" + Path.Combine(folder, "logs"), "Unleashed Legacy", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            }
            return code;
        }
    }
}
