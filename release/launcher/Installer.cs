// What the installer does, without its window: the player's own disc in, the port out.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

public sealed class InstallError : Exception
{
    public readonly string Key;
    public int Code;
    public InstallError(string key, string detail) : base(detail) { Key = key; }
}

// The programs an install starts end with it, whatever happens to the launcher.
static class Jobs
{
    [StructLayout(LayoutKind.Sequential)]
    struct Limits
    {
        public long ProcessTime, JobTime; public uint Flags; public UIntPtr Least, Most; public uint Active; public UIntPtr Affinity; public uint Priority, Scheduling;
        public ulong R, W, O, RB, WB, OB; public UIntPtr ProcessMemory, JobMemory, PeakProcess, PeakJob;
    }
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr CreateJobObject(IntPtr attributes, string name);
    [DllImport("kernel32.dll")] static extern bool SetInformationJobObject(IntPtr job, int kind, ref Limits limits, int size);
    [DllImport("kernel32.dll")] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    static readonly IntPtr job = Make();
    static IntPtr Make()
    {
        IntPtr made = CreateJobObject(IntPtr.Zero, null);
        var limits = new Limits { Flags = 0x2000 };  // Ended when the job closes.
        SetInformationJobObject(made, 9, ref limits, Marshal.SizeOf(typeof(Limits)));
        return made;
    }
    public static void Add(Process process) { try { AssignProcessToJobObject(job, process.Handle); } catch { } }
}

public sealed class Installer
{
    public const string Version = "1.6.1", GameId = "RSVE8P", TitleKey = "00010000-52535645";
    // The three files that hold the game's code, as they are on the disc the port was made for.
    static readonly string[,] Known =
    {
        { @"sys\main.dol", "a44f4904ad3f18eadf3edaff493d53336b784d2ed14868496f025a1cc1e8edca" },
        { @"files\moduleA.rso", "e95eba0b435f3934c309cc7e1c5f2308c9f85f2de5b1d5bbc27ef8f344e06da0" },
        { @"files\ProjectSWA_R.sel", "2d7cc903ee097d754515f352f9ea9119face743b1cbff2741807ad448e5cb4b1" },
    };
    const long DiscBytes = 3900000000L, WorkBytes = 2400000000L;
    public const long NeededBytes = DiscBytes + WorkBytes;

    public readonly string Kit;
    public volatile string Step = "";     // A key of Words.
    public double Progress;               // 0 to 1.
    public volatile bool Cancelled;
    // Half of the processor, and only what nothing else asks for: slower, with the computer free for other things.
    public volatile bool Light = Environment.ProcessorCount <= 4;
    public string LogPath = "";
    Process running;
    StreamWriter log;
    readonly object gate = new object();

    public Installer(string kit) { Kit = kit; }

    public static bool HasKit(string folder) { return File.Exists(Path.Combine(folder, "kit", "title_build.py")); }

    // --- Checks before anything is written.
    // Returns null when the image is the right game, or the key of what is wrong.
    public string Examine(string source)
    {
        source = Short(source);
        if (Directory.Exists(source)) return DiscFolder(source) != null ? null : "bad_folder";
        if (!File.Exists(source)) return source.Length >= 248 ? "long_path" : "bad_file";
        string text, program = Tool(@"dolphin\DolphinTool.exe"), wrong = Complete(source);
        if (wrong != null) { Note(source, wrong, ""); return wrong; }
        try { text = Ask(program, "header -i " + Quote(source)); }
        catch (InstallError e)
        {
            // Windows ends a program with one of its own codes, 0xC..., when a library it needs is missing or fails.
            wrong = e.Code < 0 ? "no_runtime" : "bad_file";
            Note(source, wrong, "exit code 0x" + e.Code.ToString("X8") + "\r\n" + e.Message);
            return wrong;
        }
        catch (Exception e) { Note(source, "no_tools", e.Message); return "no_tools"; }
        Match id = Regex.Match(text, @"Game ID:\s*(\w+)"), revision = Regex.Match(text, @"Revision:\s*(\d+)");
        if (!id.Success) return "bad_file";
        if (id.Groups[1].Value != GameId) return id.Groups[1].Value.StartsWith("RSV") ? "bad_region" : "bad_game";
        return revision.Success && revision.Groups[1].Value != "0" ? "bad_revision" : null;
    }

    // A disc already taken apart: the folder with sys and files, or the one above it.
    // The disc tool says only that it can't open an image. This says why: another program holds it, or the copy isn't whole.
    static string Complete(string source)
    {
        try
        {
            using (var file = new FileStream(source, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
            {
                var head = new byte[0x34];
                int have = 0, more;
                while (have < head.Length && (more = file.Read(head, have, head.Length - have)) > 0) have += more;
                if (have < head.Length) return "cut_file";
                string kind = Encoding.ASCII.GetString(head, 0, 3);
                if ((kind != "RVZ" && kind != "WIA") || head[3] != 1) return null;
                long size = 0;  // RVZ and WIA images hold their own size, at 0x2c.
                for (int i = 0x2c; i < 0x34; i++) size = size << 8 | head[i];
                return file.Length < size ? "cut_file" : null;
            }
        }
        catch (UnauthorizedAccessException) { return "busy_file"; }
        catch (IOException) { return "busy_file"; }
    }
    static string Long(string path) { return path.Length < 248 || path.StartsWith(@"\\") ? path : @"\\?\" + path; }
    // The short form of a path of 260 characters or more, which .NET and the disc tool don't open.
    static string Short(string path)
    {
        if (path.Length < 248) return path;
        var text = new StringBuilder(1024);
        return GetShortPathName(Long(path), text, text.Capacity) > 0 ? text.ToString().Replace(@"\\?\", "") : path;
    }
    // What went wrong with a disc image, beside the installer, for whoever has to find out.
    static void Note(string source, string wrong, string detail)
    {
        try
        {
            long size = -1;
            try { size = new FileInfo(source).Length; } catch (Exception) { }
            File.WriteAllText(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "disc-error.txt"), "Unleashed Legacy " + Version + "\r\n" + wrong + "\r\n" + source + "\r\n" + size + " bytes, path of " + source.Length + " characters\r\n" + Environment.OSVersion + "\r\n" + detail + "\r\n", Encoding.UTF8);
        }
        catch (Exception) { }
    }
    static string DiscFolder(string folder)
    {
        foreach (string f in new[] { folder, Path.Combine(folder, "DATA") })
            if (File.Exists(Path.Combine(f, @"sys\main.dol")) && File.Exists(Path.Combine(f, @"files\moduleA.rso"))) return f;
        return null;
    }

    public static long FreeBytes(string folder)
    {
        ulong free, total, all;
        string at = Path.GetFullPath(folder);
        while (at != null && !Directory.Exists(at)) at = Path.GetDirectoryName(at);
        return at != null && GetDiskFreeSpaceEx(at, out free, out total, out all) ? (long)free : 0;
    }

    public static string CheckFolder(string folder)
    {
        try
        {
            string full = Path.GetFullPath(folder);
            if (Path.GetPathRoot(full) == full) return "bad_target";
            string at = full;
            while (at != null && !Directory.Exists(at)) at = Path.GetDirectoryName(at);
            if (at == null) return "bad_target";
            string probe = Path.Combine(at, ".prueba-" + Guid.NewGuid().ToString("N"));
            File.WriteAllText(probe, "");
            File.Delete(probe);
            return FreeBytes(full) < NeededBytes ? "no_space" : null;
        }
        catch { return "bad_target"; }
    }

    public static string CheckComputer()
    {
        return Environment.Is64BitOperatingSystem && (Modern || RunsHere(@"runtime-older\wii-recomp.exe")) ? null : "old_processor";
    }
    // With AVX2 (Intel from 2013, AMD from 2017) or without: the console and the game are built for one or the other.
    // UNLEASHED_LEGACY_OLDER=1 installs the one for older processors, for trying it.
    static bool Modern { get { return IsProcessorFeaturePresent(40) && Environment.GetEnvironmentVariable("UNLEASHED_LEGACY_OLDER") != "1"; } }
    // The console looks at the processor before anything else, and says so with its exit code.
    static bool RunsHere(string program)
    {
        string kit = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "kit"), path = Path.Combine(kit, program);
        var info = new ProcessStartInfo(path, "--check-processor") { UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = Path.Combine(kit, "runtime") };
        info.EnvironmentVariables["PATH"] = Path.Combine(kit, "runtime") + ";" + Environment.SystemDirectory;
        try { using (var process = Process.Start(info)) return process.WaitForExit(20000) && process.ExitCode == 0; } catch (System.ComponentModel.Win32Exception) { return false; }
    }

    // --- The install.
    public void Run(string source, string target, string language)
    {
        target = Path.GetFullPath(target).TrimEnd('\\');
        string work = WorkFolder(target), logs = Path.Combine(target, "logs");
        Directory.CreateDirectory(logs);
        whole = null;
        LogPath = Path.Combine(logs, "instalacion-" + DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".log");
        log = new StreamWriter(LogPath, false, new UTF8Encoding(false)) { AutoFlush = true };
        var clock = Stopwatch.StartNew();
        try
        {
            Say("Unleashed Legacy " + Version + " -> " + target);
            Say(Computer() + (Light ? ", light mode" : ""));
            if (GameRunning(target)) throw new InstallError("game_open", "the game is open in this folder");
            Erase(work);
            string disc = Path.Combine(work, "disc");
            Directory.CreateDirectory(disc);

            Enter("step_extract", 0.0);
            source = Short(source);
            string ready = Directory.Exists(source) ? DiscFolder(source) : null;
            if (ready != null) CopyTree(ready, Path.Combine(disc, "DATA"), 0.0, 0.33);
            else
            {
                using (var watch = new Timer(delegate { Advance(0.33 * Math.Min(1, (double)Size(disc) / 3840000000.0)); }, null, 700, 700))
                    Do(Tool(@"dolphin\DolphinTool.exe"), "extract -i " + Quote(source) + " -o " + Quote(disc) + " -g -q", null, null);
            }
            string game = DiscFolder(disc);
            if (game == null) throw new InstallError("bad_file", "nothing usable came out of the disc");

            Enter("step_check", 0.33);
            for (int i = 0; i < Known.GetLength(0); i++)
            {
                string found = Hash(Path.Combine(game, Known[i, 0]));
                Say(Known[i, 0] + " " + found);
                if (found != Known[i, 1]) throw new InstallError("bad_contents", Known[i, 0] + " isn't the one the port was made for");
            }

            // An update whose game comes out the same keeps the one that is there: this is what takes minutes.
            string made = null, same = SameGame(target);
            if (same != null) { Say("the game's code hasn't changed: title.dll stays"); whole = same; }
            else
            {
                Enter("step_translate", 0.36);
                string build = Path.Combine(work, "build");
                using (var watch = new Timer(delegate { Advance(Progress + (0.60 - Progress) * 0.02); }, null, 700, 700))
                    Do(Tool(@"python\python.exe"), "-I -X utf8 " + Quote(Path.Combine(Kit, "title_build.py")) + " " + Quote(Kit) + " " + Quote(Path.Combine(game, "sys")) + " " + Quote(build) + (Modern ? "" : " x86-64-v2"), null, null);

                Enter("step_compile", 0.60);
                made = Path.Combine(build, @"recomp\build");
                Compile(made);
            }

            Enter("step_place", 0.96);
            if (GameRunning(target)) throw new InstallError("game_open", "the game is open in this folder");
            Place(target, game, made, language);
            Advance(1);
            Say("done in " + (int)clock.Elapsed.TotalSeconds + " s");
        }
        catch (Exception e) { Say("STOPPED: " + e); throw; }
        finally
        {
            try { Erase(work); } catch (Exception e) { Say("left behind: " + work + ": " + e.Message); }
            log.Dispose();
        }
    }

    // On the same disk, the computer's own temporary folder: OneDrive uploads what is written on the desktop as it is being written.
    static string WorkFolder(string target)
    {
        string temporary = Path.GetFullPath(Path.GetTempPath());
        return string.Equals(Path.GetPathRoot(temporary), Path.GetPathRoot(target), StringComparison.OrdinalIgnoreCase) ? Path.Combine(temporary, "UnleashedLegacy-install") : Path.Combine(target, "_instalando");
    }

    void Place(string target, string game, string made, string language)
    {
        string runtime = Path.Combine(target, "runtime"), kept = Path.Combine(target, "game");
        Directory.CreateDirectory(runtime);
        foreach (string file in Directory.GetFiles(Path.Combine(Kit, "runtime")))
            if (Path.GetExtension(file) != ".a") Put(file, Path.Combine(runtime, Path.GetFileName(file)), true);
        if (!Modern) Put(Path.Combine(Kit, @"runtime-older\wii-recomp.exe"), Path.Combine(runtime, "wii-recomp.exe"), true);
        if (made != null) Put(Path.Combine(made, "title.dll"), Path.Combine(runtime, "title.dll"), true);
        // The player's settings, and pictures they changed, stay as they are.
        foreach (string file in Directory.GetFiles(Path.Combine(Kit, "defaults"))) Put(file, Path.Combine(runtime, Path.GetFileName(file)), false);
        string data = Path.Combine(runtime, "title-data", TitleKey);
        Directory.CreateDirectory(data);
        string recipes = Path.Combine(Kit, @"hints\shaders.bin");
        if (File.Exists(recipes)) Put(recipes, Path.Combine(data, "shaders.bin"), false);
        // The old one goes once the new one is beside it.
        string beside = Path.Combine(target, "game-new");
        Erase(beside);
        Relocate(game, beside);
        Erase(kept);
        Relocate(beside, kept);
        Directory.CreateDirectory(Path.Combine(target, "saves"));
        // For texture packs, with a guide to make them. What the player has there isn't touched.
        string textures = Path.Combine(target, "Textures"), guides = Path.Combine(Kit, "textures");
        Directory.CreateDirectory(textures);
        if (Directory.Exists(guides)) foreach (string file in Directory.GetFiles(guides)) Put(file, Path.Combine(textures, Path.GetFileName(file)), true);
        string mine = System.Reflection.Assembly.GetExecutingAssembly().Location, from = Path.GetDirectoryName(mine);
        if (!Same(from, target))
        {
            Put(mine, Path.Combine(target, Path.GetFileName(mine)), true);
            foreach (string name in new[] { "LICENSE.txt", "CREDITS.md", "LEEME.txt", "README.txt" })
                if (File.Exists(Path.Combine(from, name))) Put(Path.Combine(from, name), Path.Combine(target, name), true);
            string licences = Path.Combine(Kit, "licenses");
            if (Directory.Exists(licences)) CopyTree(licences, Path.Combine(target, "licenses"), 0.97, 0.99);
        }
        // Written last: with it, the folder is an installed game.
        File.WriteAllText(Path.Combine(target, "install.json"), "{\n  \"version\": \"" + Version + "\",\n  \"game\": \"" + GameId + "\",\n  \"language\": \"" + language + "\",\n  \"title_sha256\": \"" + Hash(Path.Combine(runtime, "title.dll")) + "\"" + (whole != null ? ",\n  \"game_code\": \"" + whole + "\"" : "") + "\n}\n");
    }

    // --- Playing.
    public static bool Installed(string folder)
    {
        return File.Exists(Path.Combine(folder, "install.json")) && File.Exists(Path.Combine(folder, @"runtime\wii-recomp.exe"))
            && File.Exists(Path.Combine(folder, @"runtime\title.dll")) && File.Exists(Path.Combine(folder, @"game\sys\main.dol"));
    }

    public static string LanguageOf(string folder)
    {
        try { Match m = Regex.Match(File.ReadAllText(Path.Combine(folder, "install.json")), "\"language\": \"(\\w+)\""); if (m.Success) return m.Groups[1].Value; } catch { }
        return "en";
    }

    // Runs the game and stays, unseen, writing its log, until it ends. Returns its exit code.
    public static int Play(string folder, Action started)
    {
        string runtime = Path.Combine(folder, "runtime"), logs = Path.Combine(folder, "logs");
        Directory.CreateDirectory(logs);
        string[] old = Directory.GetFiles(logs, "partida-*.log");
        Array.Sort(old);
        for (int i = 0; i < old.Length - 9; i++) try { File.Delete(old[i]); } catch { }
        var info = new ProcessStartInfo(Path.Combine(runtime, "wii-recomp.exe"), @"..\game\sys")
        { WorkingDirectory = runtime, UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true };
        info.EnvironmentVariables["WII_RECOMP_SAVES"] = @"..\saves";
        info.EnvironmentVariables["WII_RECOMP_LANGUAGE"] = Words.WiiNumber(LanguageOf(folder));
        using (var log = new StreamWriter(Path.Combine(logs, "partida-" + DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".log"), false, new UTF8Encoding(false)) { AutoFlush = true })
        using (var process = new Process { StartInfo = info })
        {
            DataReceivedEventHandler write = delegate(object s, DataReceivedEventArgs e) { if (e.Data != null) lock (log) log.WriteLine(e.Data); };
            process.OutputDataReceived += write;
            process.ErrorDataReceived += write;
            process.Start();
            process.BeginOutputReadLine();
            process.BeginErrorReadLine();
            if (started != null) started();
            process.WaitForExit();
            return process.ExitCode;
        }
    }

    static bool GameRunning(string folder)
    {
        string program = Path.Combine(folder, @"runtime\wii-recomp.exe");
        if (!File.Exists(program)) return false;
        try { using (File.Open(program, FileMode.Open, FileAccess.ReadWrite)) return false; } catch (IOException) { return true; }
    }

    // --- Tools.
    public void Cancel()
    {
        Cancelled = true;
        lock (gate) try { if (running != null && !running.HasExited) Process.Start(new ProcessStartInfo("taskkill", "/F /T /PID " + running.Id) { CreateNoWindow = true, UseShellExecute = false }).WaitForExit(); } catch { }
    }
    string Tool(string name) { return Path.Combine(Kit, "toolchain", name); }
    static string Quote(string path) { return "\"" + path.TrimEnd('\\') + "\""; }
    void Enter(string step, double at) { Say("== " + step); Step = step; Advance(at); }
    void Advance(double to) { if (Cancelled) throw new InstallError("cancelled", "cancelled"); if (to > Progress) Progress = to; }
    void Say(string text) { lock (gate) try { log.WriteLine(text); } catch { } }

    // Compiles the game, and doesn't give up at the first trouble: Clang ends by itself now and then, in one file or
    // another, and the next time the same file is fine. What came out is compared with the kit's list of sums.
    void Compile(string made)
    {
        const int Turns = 6;
        string list = Path.Combine(made, "build.ninja");
        int jobs = Compilers();
        var lowered = new HashSet<string>();
        for (int turn = 1; ; turn++)
        {
            var failed = new List<string>();
            InstallError error = null;
            bool first = turn == 1;
            try
            {
                Do(Tool(@"bin\ninja.exe"), "-k 20 -j " + jobs + " title.dll", made, delegate(string line)
                {
                    Match m = Regex.Match(line, @"^\[(\d+)/(\d+)\]");
                    if (m.Success && first) Advance(0.60 + 0.36 * int.Parse(m.Groups[1].Value) / Math.Max(1, int.Parse(m.Groups[2].Value)));
                    m = Regex.Match(line, @"^FAILED: (?:\[code=-?\d+\] )?(obj/\S+\.o)");
                    if (m.Success) failed.Add(m.Groups[1].Value);
                });
            }
            catch (InstallError e) { if (e.Key != "tool_failed") throw; error = e; }
            if (error == null)
            {
                List<string> wrong = Differing(made, lowered);
                if (wrong.Count == 0) { if (lowered.Count == 0) whole = GameCode(); return; }
                Say(wrong.Count + " objects aren't as they should be: " + string.Join(" ", wrong.GetRange(0, Math.Min(20, wrong.Count))));
                // The same every time, on a computer whose compiler doesn't fail: not damage, so it is taken as it is.
                if (turn >= 3) return;
                foreach (string name in wrong) File.Delete(Path.Combine(made, name));
            }
            else
            {
                if (turn == Turns) throw new InstallError(failed.Count > 0 ? "compiler_failed" : "tool_failed", error.Message);
                // The same again twice; then these files alone with less asked of the compiler. The game does the same.
                if (turn >= 2 && failed.Count > 0)
                {
                    string text = File.ReadAllText(list), flags = Regex.Match(text, @"^cflags = (.*)$", RegexOptions.Multiline).Groups[1].Value.TrimEnd('\r');
                    foreach (string name in failed)
                    {
                        lowered.Add(name);
                        string level = turn >= 4 ? "-O0" : "-O1";
                        text = Regex.Replace(text, "^(build " + Regex.Escape(name) + @": cc \S+)\r?\n(  cflags = .*\n)?", delegate(Match m) { return m.Groups[1].Value + "\n  cflags = " + flags.Replace("-O2", level) + "\n"; }, RegexOptions.Multiline);
                    }
                    File.WriteAllText(list, text, new UTF8Encoding(false));
                }
            }
            jobs = Math.Max(1, jobs / 2);
            Say("== step_compile, again: " + failed.Count + " files failed, " + jobs + " at once");
        }
    }

    // What the kit's game comes out as: the list of its objects' sums, one for each kind of processor. Null without a list.
    string whole;  // The same, of the game being installed, when every object came out as listed.
    string GameCode()
    {
        string sums = Path.Combine(Kit, Modern ? "objects-x86-64-v3.txt" : "objects-x86-64-v2.txt");
        return File.Exists(sums) ? Hash(sums) : null;
    }
    // The kit's game when the folder already holds it, whole and for this processor; null when it has to be built.
    // UNLEASHED_LEGACY_REBUILD=1 always builds it.
    string SameGame(string target)
    {
        try
        {
            string code = GameCode(), title = Path.Combine(target, @"runtime\title.dll");
            if (code == null || !Installed(target) || Environment.GetEnvironmentVariable("UNLEASHED_LEGACY_REBUILD") == "1") return null;
            string text = File.ReadAllText(Path.Combine(target, "install.json")), had = Regex.Match(text, "\"game_code\": \"(\\w+)\"").Groups[1].Value;
            if (had == "") had = CodeBefore(target, Regex.Match(text, "\"version\": \"([^\"]+)\"").Groups[1].Value);
            return had == code && Regex.Match(text, "\"title_sha256\": \"(\\w+)\"").Groups[1].Value == Hash(title) ? code : null;
        }
        catch (Exception e) { Say("looking at the game that is there: " + e.Message); return null; }
    }
    // Versions 1.5.0 to 1.6.1 didn't note it, and share one game. The log of the last install that ended says for which
    // processor it was built, and whether anything in it came out otherwise.
    static string CodeBefore(string target, string version)
    {
        if (version != "1.5.0" && version != "1.6.0" && version != "1.6.1") return null;
        string[] logs = Directory.GetFiles(Path.Combine(target, "logs"), "instalacion-*.log");
        Array.Sort(logs, StringComparer.Ordinal);
        for (int i = logs.Length - 1; i >= 0; i--)
        {
            string text;
            using (var file = new StreamReader(new FileStream(logs[i], FileMode.Open, FileAccess.Read, FileShare.ReadWrite))) text = file.ReadToEnd();
            if (!Regex.IsMatch(text, @"^done in \d+ s", RegexOptions.Multiline)) continue;
            if (!text.StartsWith("Unleashed Legacy " + version + " ") || text.Contains("== step_compile, again") || text.Contains("aren't as they should be")) return null;
            return text.Contains("MB of memory free, x86-64-v3") ? "f75c6ddfb878c219ed5f5c53c4951f38956445ff622d75e2ad9a6030ac82ba7a" : text.Contains("MB of memory free, x86-64-v2") ? "f20359519c92726f9e86c1d9947e03275f0997703b772b3e54f8551ce6080f2f" : null;
        }
        return null;
    }

    List<string> Differing(string made, HashSet<string> except)
    {
        var wrong = new List<string>();
        string sums = Path.Combine(Kit, Modern ? "objects-x86-64-v3.txt" : "objects-x86-64-v2.txt");
        if (!File.Exists(sums)) return wrong;
        foreach (string line in File.ReadAllLines(sums))
        {
            string[] words = line.Split(' ');
            if (words.Length != 2 || except.Contains(words[1])) continue;
            string file = Path.Combine(made, words[1]);
            if (!File.Exists(file) || !Hash(file).StartsWith(words[0])) wrong.Add(words[1]);
        }
        return wrong;
    }

    // For the log: what it takes to understand a failure on a computer that isn't at hand.
    static string Computer()
    {
        var memory = new MemoryStatus { Length = 64 };
        GlobalMemoryStatusEx(ref memory);
        object name = null;
        try { name = Microsoft.Win32.Registry.GetValue(@"HKEY_LOCAL_MACHINE\HARDWARE\DESCRIPTION\System\CentralProcessor\0", "ProcessorNameString", null); } catch (Exception) { }
        return (name ?? "unknown processor") + ", " + Environment.ProcessorCount + " threads, " + (memory.FreePhysical >> 20) + " MB of memory free, " + (Modern ? "x86-64-v3" : "x86-64-v2");
    }

    // As many compilers at once as the processor and the memory take: each uses up to 400 MB.
    int Compilers()
    {
        var memory = new MemoryStatus { Length = 64 };
        long free = GlobalMemoryStatusEx(ref memory) ? (long)memory.FreePhysical : 4L << 30;
        return Math.Max(1, (int)Math.Min(Light ? Environment.ProcessorCount / 2 : Environment.ProcessorCount, free / (400L << 20)));
    }

    ProcessStartInfo Info(string program, string arguments, string folder)
    {
        var info = new ProcessStartInfo(program, arguments) { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true, StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8 };
        if (folder != null) info.WorkingDirectory = folder;
        // Nothing of the computer's own compilers or Python gets in the way.
        foreach (string name in new[] { "PYTHONHOME", "PYTHONPATH", "CPATH", "C_INCLUDE_PATH", "LIBRARY_PATH", "MSYS2_ROOT", "NINJA_STATUS", "VULKAN_SDK" }) info.EnvironmentVariables.Remove(name);
        info.EnvironmentVariables["PATH"] = Environment.SystemDirectory;
        return info;
    }

    string Ask(string program, string arguments)
    {
        using (var process = Process.Start(Info(program, arguments, null)))
        {
            Jobs.Add(process);
            var errors = new StringBuilder();
            process.ErrorDataReceived += delegate(object s, DataReceivedEventArgs e) { if (e.Data != null) lock (errors) errors.AppendLine(e.Data); };
            process.BeginErrorReadLine();
            string text = process.StandardOutput.ReadToEnd();
            process.WaitForExit();
            if (process.ExitCode != 0) throw new InstallError("bad_file", text + errors) { Code = process.ExitCode };
            return text;
        }
    }

    void Do(string program, string arguments, string folder, Action<string> each)
    {
        Say("> " + program + " " + arguments);
        Exception failed = null;
        using (var process = new Process { StartInfo = Info(program, arguments, folder) })
        {
            DataReceivedEventHandler read = delegate(object s, DataReceivedEventArgs e)
            {
                if (e.Data == null) return;
                if (e.Data.Length < 2000) Say(e.Data);
                if (each != null) try { each(e.Data); } catch (Exception x) { failed = x; }
            };
            process.OutputDataReceived += read;
            process.ErrorDataReceived += read;
            process.Start();
            Jobs.Add(process);
            lock (gate) running = process;
            try { process.PriorityClass = Light ? ProcessPriorityClass.Idle : ProcessPriorityClass.BelowNormal; } catch { }
            process.BeginOutputReadLine();
            process.BeginErrorReadLine();
            process.WaitForExit();
            lock (gate) running = null;
            if (Cancelled) throw new InstallError("cancelled", "cancelled");
            if (failed != null) throw failed;
            if (process.ExitCode != 0) throw new InstallError("tool_failed", Path.GetFileName(program) + " ended with " + process.ExitCode);
        }
    }

    static string Hash(string path)
    {
        using (var sha = SHA256.Create()) using (var file = File.OpenRead(path)) return BitConverter.ToString(sha.ComputeHash(file)).Replace("-", "").ToLowerInvariant();
    }
    static void Put(string from, string to, bool replace)
    {
        if (File.Exists(to) && !replace || Same(from, to)) return;
        File.Copy(from, to, true);
        File.SetAttributes(to, FileAttributes.Normal);
    }
    // OneDrive marks folders as read only, and it or an antivirus may hold a file for a moment.
    static void Erase(string folder)
    {
        for (int tries = 0; Directory.Exists(folder); tries++)
        {
            try
            {
                foreach (var entry in new DirectoryInfo(folder).GetFileSystemInfos("*", SearchOption.AllDirectories))
                    if ((entry.Attributes & FileAttributes.ReadOnly) != 0) entry.Attributes &= ~FileAttributes.ReadOnly;
                new DirectoryInfo(folder).Attributes = FileAttributes.Directory;
                Directory.Delete(folder, true);
            }
            catch (Exception) { if (tries == 20) throw; Thread.Sleep(500); }
        }
    }
    // A folder with a file someone holds can't be moved: after a while, it is copied.
    void Relocate(string from, string to)
    {
        for (int tries = 0; tries < 10; tries++)
        {
            try { Directory.Move(from, to); return; }
            catch (Exception e) { Say("moving " + from + ": " + e.Message); Thread.Sleep(500); }
        }
        CopyTree(from, to, 0.96, 0.99);
        try { Erase(from); } catch (Exception e) { Say("left behind: " + from + ": " + e.Message); }
    }
    static bool Same(string a, string b) { return string.Equals(Path.GetFullPath(a).TrimEnd('\\'), Path.GetFullPath(b).TrimEnd('\\'), StringComparison.OrdinalIgnoreCase); }
    void CopyTree(string from, string to, double first, double last)
    {
        string[] files = Directory.GetFiles(from, "*", SearchOption.AllDirectories);
        for (int i = 0; i < files.Length; i++)
        {
            string target = Path.Combine(to, files[i].Substring(from.TrimEnd('\\').Length + 1));
            Directory.CreateDirectory(Path.GetDirectoryName(target));
            Put(files[i], target, true);
            Advance(first + (last - first) * (i + 1) / files.Length);
        }
    }
    static long Size(string folder)
    {
        long sum = 0;
        try { foreach (var file in new DirectoryInfo(folder).GetFiles("*", SearchOption.AllDirectories)) sum += file.Length; } catch { }
        return sum;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct MemoryStatus { public uint Length, Load; public ulong Physical, FreePhysical, Page, FreePage, Virtual, FreeVirtual, FreeExtended; }
    [DllImport("kernel32.dll")] static extern bool GlobalMemoryStatusEx(ref MemoryStatus status);
    [DllImport("kernel32.dll")] static extern bool IsProcessorFeaturePresent(uint feature);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern int GetShortPathName(string path, StringBuilder text, int size);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool GetDiskFreeSpaceEx(string folder, out ulong free, out ulong total, out ulong all);
}
