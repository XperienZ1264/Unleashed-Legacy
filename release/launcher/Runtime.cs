// Microsoft Visual C++, which the disc tool needs and Windows doesn't bring. It can't be given out
// with a GPL program, so the installer has the player's computer get it from Microsoft.
using System;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Runtime.InteropServices;
using System.Security.Cryptography.X509Certificates;
using System.Threading;

static class Runtime
{
    const string From = "https://aka.ms/vc14/vc_redist.x64.exe";
    public const string Page = "https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist";
    static bool present;

    // Whether the disc tool can't start here. Asking the tool itself also finds a version that is too old.
    public static bool Missing(string kit)
    {
        if (present) return false;
        string program = Path.Combine(kit, @"toolchain\dolphin\DolphinTool.exe");
        // Without these, Windows stops everything with a message of its own about the missing library.
        uint before = SetErrorMode(0x8003);
        try
        {
            var info = new ProcessStartInfo(program) { UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true };
            info.EnvironmentVariables["PATH"] = Environment.SystemDirectory;
            using (var process = Process.Start(info))
            {
                process.OutputDataReceived += delegate { }; process.ErrorDataReceived += delegate { };
                process.BeginOutputReadLine(); process.BeginErrorReadLine();
                if (!process.WaitForExit(20000)) { try { process.Kill(); } catch (Exception) { } return false; }
                present = process.ExitCode >= 0;  // Windows' own codes, 0xC..., are negative.
                return !present;
            }
        }
        catch (Exception) { return false; }  // Not this: reading the disc says what it is.
        finally { SetErrorMode(before); }
    }

    // Downloads Microsoft's installer and opens it. Returns the text for how it went, null if all is well.
    public static string Install(string kit, Action<string, int> tell)
    {
        string folder = Path.Combine(Path.GetTempPath(), "UnleashedLegacy-" + Guid.NewGuid().ToString("N")), file = Path.Combine(folder, "vc_redist.x64.exe");
        try
        {
            Directory.CreateDirectory(folder);
            try { Download(file, tell); } catch (Exception) { return "runtime_download"; }
            if (!FromMicrosoft(file)) return "runtime_download";
            tell("runtime_installing", 0);
            // Its own window shows Microsoft's terms, and Windows asks for permission.
            try { using (var process = Process.Start(new ProcessStartInfo(file, "/install /norestart") { UseShellExecute = true })) process.WaitForExit(); }
            catch (System.ComponentModel.Win32Exception) { }
            return Missing(kit) ? "runtime_still" : null;
        }
        catch (Exception) { return "runtime_download"; }
        finally { try { Directory.Delete(folder, true); } catch (Exception) { } }
    }

    static void Download(string file, Action<string, int> tell)
    {
        ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072;  // TLS 1.2, which .NET 4 leaves off.
        var request = (HttpWebRequest)WebRequest.Create(From);
        request.Timeout = request.ReadWriteTimeout = 30000;
        using (var answer = request.GetResponse())
        using (var from = answer.GetResponseStream())
        using (var to = File.Create(file))
        {
            var piece = new byte[65536];
            long done = 0, all = answer.ContentLength;
            int some;
            while ((some = from.Read(piece, 0, piece.Length)) > 0)
            {
                to.Write(piece, 0, some);
                done += some;
                tell("runtime_downloading", all > 0 ? (int)(done * 100 / all) : 0);
            }
            if (all > 0 && done != all) throw new IOException();
        }
    }

    // Only a file that Microsoft signed, and nobody changed since, is opened.
    static bool FromMicrosoft(string file)
    {
        var what = new TrustFile { Path = file };
        what.Size = Marshal.SizeOf(what);
        IntPtr held = Marshal.AllocHGlobal(what.Size);
        try
        {
            Marshal.StructureToPtr(what, held, false);
            var data = new TrustData { Interface = 2, Choice = 1, File = held, Flags = 0x100 };
            data.Size = Marshal.SizeOf(data);
            var action = new Guid("00AAC56B-CD44-11d0-8CC2-00C04FC295EE");
            if (WinVerifyTrust(new IntPtr(-1), ref action, ref data) != 0) return false;
            return X509Certificate.CreateFromSignedFile(file).Subject.Contains("O=Microsoft Corporation");
        }
        catch (Exception) { return false; }
        finally { Marshal.DestroyStructure(held, typeof(TrustFile)); Marshal.FreeHGlobal(held); }
    }

    [StructLayout(LayoutKind.Sequential)] struct TrustFile { public int Size; [MarshalAs(UnmanagedType.LPWStr)] public string Path; public IntPtr Handle, Subject; }
    [StructLayout(LayoutKind.Sequential)] struct TrustData { public int Size; public IntPtr Policy, Sip; public uint Interface, Revocation, Choice; public IntPtr File; public uint State; public IntPtr StateData, Url; public uint Flags, Context; public IntPtr Signature; }
    [DllImport("wintrust.dll")] static extern int WinVerifyTrust(IntPtr window, ref Guid action, ref TrustData data);
    [DllImport("kernel32.dll")] static extern uint SetErrorMode(uint mode);
}
