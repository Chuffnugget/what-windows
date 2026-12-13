// Run test windows on a private Win32 desktop. Never activate or switch to it.
using System;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

public static class WhatTestDesktop
{
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct StartupInfo
    {
        public int size;
        public string reserved, desktop, title;
        public int x, y, width, height, charsX, charsY, fill, flags;
        public short show, reservedSize;
        public IntPtr reservedData, input, output, error;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct ProcessInfo { public IntPtr process, thread; public int processId, threadId; }

    [StructLayout(LayoutKind.Sequential)]
    struct JobLimits
    {
        public long processTime, jobTime;
        public uint flags;
        public UIntPtr minWorkingSet, maxWorkingSet;
        public uint activeProcesses;
        public UIntPtr affinity;
        public uint priorityClass, schedulingClass;
        public ulong readOperations, writeOperations, otherOperations, readBytes, writeBytes, otherBytes;
        public UIntPtr processMemory, jobMemory, peakProcessMemory, peakJobMemory;
    }

    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr CreateDesktop(string name, IntPtr device, IntPtr mode, int flags, uint access, IntPtr security);
    [DllImport("user32.dll")] static extern bool CloseDesktop(IntPtr desktop);
    [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")] static extern IntPtr GetThreadDesktop(uint thread);
    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool GetUserObjectInformation(IntPtr handle, int index, StringBuilder value, int length, out int needed);
    [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr CreateJobObject(IntPtr security, string name);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool SetInformationJobObject(IntPtr job, int infoClass, ref JobLimits limits, int size);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool CreateProcess(string application, StringBuilder command, IntPtr processSecurity, IntPtr threadSecurity,
        bool inheritHandles, uint flags, IntPtr environment, string directory, ref StartupInfo startup, out ProcessInfo process);
    [DllImport("kernel32.dll", SetLastError = true)] static extern uint ResumeThread(IntPtr thread);
    [DllImport("kernel32.dll", SetLastError = true)] static extern uint WaitForSingleObject(IntPtr handle, uint milliseconds);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool GetExitCodeProcess(IntPtr process, out int code);
    [DllImport("kernel32.dll")] static extern bool TerminateProcess(IntPtr process, uint code);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32.dll")] static extern IntPtr GetStdHandle(int which);
    [DllImport("kernel32.dll")] static extern IntPtr GetCurrentProcess();
    [DllImport("kernel32.dll", SetLastError = true)]
    static extern bool DuplicateHandle(IntPtr sourceProcess, IntPtr source, IntPtr targetProcess, out IntPtr target,
        uint access, bool inherit, uint options);

    static void Require(bool success, string operation)
    {
        if (!success) {
            int error = Marshal.GetLastWin32Error();
            throw new Win32Exception(error, operation + " failed: " + new Win32Exception(error).Message);
        }
    }

    public static bool IsCurrent(string name)
    {
        var actual = new StringBuilder(256);
        int needed;
        return GetUserObjectInformation(GetThreadDesktop(GetCurrentThreadId()), 2 /* UOI_NAME */, actual,
            actual.Capacity * 2, out needed) && String.Equals(name, actual.ToString(), StringComparison.Ordinal);
    }

    static IntPtr InheritStandardHandle(int which)
    {
        IntPtr result;
        IntPtr process = GetCurrentProcess();
        Require(DuplicateHandle(process, GetStdHandle(which), process, out result, 0, true, 2), "Redirecting test output");
        return result;
    }

    // Windows argv parsing treats backslashes before a quote (including the closing quote) specially.
    static void AppendArgument(StringBuilder command, string value)
    {
        if (command.Length > 0) command.Append(' ');
        command.Append('"');
        int slashes = 0;
        foreach (char c in value) {
            if (c == '\\') { ++slashes; continue; }
            if (c == '"') command.Append('\\', slashes + 1);
            command.Append('\\', slashes).Append(c);
            slashes = 0;
        }
        command.Append('\\', slashes * 2).Append('"');
    }

    static int Main(string[] args)
    {
        IntPtr desktop = IntPtr.Zero, job = IntPtr.Zero;
        var startup = new StartupInfo();
        var child = new ProcessInfo();
        bool assigned = false;
        try {
            if (args.Length == 2 && args[0] == "--arguments") {
                using (var input = new BinaryReader(File.OpenRead(args[1]))) {
                    args = new string[input.ReadInt32()];
                    for (int i = 0; i < args.Length; ++i) args[i] = input.ReadString();
                }
            }
            if (args.Length == 0 || !Path.IsPathRooted(args[0])) throw new ArgumentException("An absolute test executable path is required.");
            var command = new StringBuilder();
            foreach (string argument in args) AppendArgument(command, argument);
            startup.size = Marshal.SizeOf(typeof(StartupInfo));
            startup.desktop = "WHAT.Tests." + Guid.NewGuid().ToString("N");
            desktop = CreateDesktop(startup.desktop, IntPtr.Zero, IntPtr.Zero, 0, 0x10000000 /* GENERIC_ALL */, IntPtr.Zero);
            Require(desktop != IntPtr.Zero, "Creating private test desktop");
            Environment.SetEnvironmentVariable("WHAT_TEST_DESKTOP", startup.desktop);
            job = CreateJobObject(IntPtr.Zero, null);
            Require(job != IntPtr.Zero, "Creating test process group");
            var limits = new JobLimits { flags = 0x2000 /* KILL_ON_JOB_CLOSE */ };
            Require(SetInformationJobObject(job, 9, ref limits, Marshal.SizeOf(typeof(JobLimits))), "Configuring test process group");
            startup.flags = 0x100; // STARTF_USESTDHANDLES; noninteractive tests get no stdin.
            startup.output = InheritStandardHandle(-11);
            startup.error = InheritStandardHandle(-12);
            // A suspended child can join the kill-on-close job before creating any windows or descendants.
            Require(CreateProcess(args[0], command, IntPtr.Zero, IntPtr.Zero, true, 0x08000004 /* NO_WINDOW | SUSPENDED */,
                IntPtr.Zero, null, ref startup, out child), "Starting isolated test");
            Require(AssignProcessToJobObject(job, child.process), "Assigning isolated test");
            assigned = true;
            Require(ResumeThread(child.thread) != uint.MaxValue, "Resuming isolated test");
            Require(WaitForSingleObject(child.process, uint.MaxValue) == 0, "Waiting for isolated test");
            int code;
            Require(GetExitCodeProcess(child.process, out code), "Reading test result");
            return code;
        } catch (Exception error) {
            Console.Error.WriteLine("Private desktop: " + error.Message);
            return 1;
        } finally {
            if (!assigned && child.process != IntPtr.Zero) TerminateProcess(child.process, 1);
            if (job != IntPtr.Zero) CloseHandle(job);
            if (child.thread != IntPtr.Zero) CloseHandle(child.thread);
            if (child.process != IntPtr.Zero) CloseHandle(child.process);
            if (startup.output != IntPtr.Zero) CloseHandle(startup.output);
            if (startup.error != IntPtr.Zero) CloseHandle(startup.error);
            if (desktop != IntPtr.Zero) CloseDesktop(desktop);
        }
    }
}
