// Heartbound Profile Editor - writes Data/SKSE/Plugins/Herzensband/Profiles/*.json for Heartbound 1.2.5+
// GPL-3.0, like Heartbound. Build: build.ps1 (the C# compiler that comes with Windows, no install).
using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Windows.Forms;
using Microsoft.Win32;

[assembly: System.Reflection.AssemblyTitle("Heartbound Profile Editor")]
[assembly: System.Reflection.AssemblyVersion("1.0.0.0")]

namespace HeartboundProfileEditor
{
    class Profile
    {
        public string Base = "", Name = "", Personality = "Romantic", Likes = "flowers", Dislikes = "weapons";
        public int Libido = 50;
        public string Orientation = "bi";
        public bool Poly;
        public string Reunion = "", Confess = "", Invite = "";
        public override string ToString() { return (Name.Length > 0 ? Name : "(no name)") + (Base.Length > 0 ? "  " + Base : ""); }
    }

    class NpcEntry
    {
        public uint LocalId; public string EditorId = "", Name = "";
        public override string ToString() { return string.Format("0x{0:X6}  {1}{2}", LocalId, Name.Length > 0 ? Name : EditorId, Name.Length > 0 && EditorId.Length > 0 ? "  (" + EditorId + ")" : ""); }
    }

    // ---------------------------------------------------------------- reading NPC records from a plugin (read only)
    static class PluginReader
    {
        public static List<NpcEntry> ReadNpcs(string path, out bool localized)
        {
            byte[] d = File.ReadAllBytes(path);
            var res = new List<NpcEntry>();
            if (d.Length < 24 || Encoding.ASCII.GetString(d, 0, 4) != "TES4") throw new Exception("This is not a Skyrim plugin.");
            uint hsize = BitConverter.ToUInt32(d, 4), flags = BitConverter.ToUInt32(d, 8);
            localized = (flags & 0x80) != 0;
            int masters = Subs(d, 24, (int)hsize).Count(s => s.Key == "MAST");
            Walk(d, 24 + (int)hsize, d.Length, masters, localized, res);
            return res.OrderBy(n => n.Name.Length > 0 ? n.Name : n.EditorId, StringComparer.OrdinalIgnoreCase).ToList();
        }

        static void Walk(byte[] d, int p, int end, int masters, bool localized, List<NpcEntry> res)
        {
            while (p + 24 <= end) {
                string typ = Encoding.ASCII.GetString(d, p, 4);
                uint size = BitConverter.ToUInt32(d, p + 4);
                if (typ == "GRUP") { Walk(d, p + 24, p + (int)size, masters, localized, res); p += (int)size; continue; }
                uint fl = BitConverter.ToUInt32(d, p + 8), fid = BitConverter.ToUInt32(d, p + 12);
                int bodyStart = p + 24; p += 24 + (int)size;
                if (typ != "NPC_" || (fid >> 24) < masters) continue;   // only the plugin's own people, no overrides
                byte[] body = new byte[size]; Array.Copy(d, bodyStart, body, 0, size);
                if ((fl & 0x40000) != 0) body = Inflate(body);
                var e = new NpcEntry { LocalId = fid & 0xFFFFFF };
                foreach (var s in Subs(body, 0, body.Length)) {
                    if (s.Key == "EDID") e.EditorId = Str(s.Value);
                    if (s.Key == "FULL" && !localized) e.Name = Str(s.Value);
                }
                res.Add(e);
            }
        }

        static byte[] Inflate(byte[] b)
        {
            using (var ms = new MemoryStream(b, 6, b.Length - 6))   // 4 bytes size + 2 bytes zlib header
            using (var z = new DeflateStream(ms, CompressionMode.Decompress))
            using (var o = new MemoryStream()) { z.CopyTo(o); return o.ToArray(); }
        }

        static List<KeyValuePair<string, byte[]>> Subs(byte[] b, int start, int len)
        {
            var o = new List<KeyValuePair<string, byte[]>>();
            int q = start, end = start + len; uint big = 0;
            while (q + 6 <= end) {
                string t = Encoding.ASCII.GetString(b, q, 4);
                int n = BitConverter.ToUInt16(b, q + 4);
                if (t == "XXXX") { big = BitConverter.ToUInt32(b, q + 6); q += 10; continue; }
                if (big > 0) { n = (int)big; big = 0; }
                if (q + 6 + n > end) break;
                var v = new byte[n]; Array.Copy(b, q + 6, v, 0, n);
                o.Add(new KeyValuePair<string, byte[]>(t, v)); q += 6 + n;
            }
            return o;
        }

        static string Str(byte[] v)
        {
            int n = Array.IndexOf(v, (byte)0); if (n < 0) n = v.Length;
            try { return new UTF8Encoding(false, true).GetString(v, 0, n); } catch { return Encoding.GetEncoding(1252).GetString(v, 0, n); }
        }
    }

    // ---------------------------------------------------------------- JSON: a tiny reader, and a writer Heartbound reads (plain UTF-8, no \u escapes)
    static class Json
    {
        public static object Parse(string s) { int i = 0; return Val(s, ref i); }
        static void Ws(string s, ref int i) { while (i < s.Length && char.IsWhiteSpace(s[i])) i++; }
        static object Val(string s, ref int i)
        {
            Ws(s, ref i);
            if (i >= s.Length) return null;
            char c = s[i];
            if (c == '{') {
                var o = new Dictionary<string, object>(); i++;
                while (true) { Ws(s, ref i); if (i >= s.Length || s[i] == '}') { i++; return o; } if (s[i] == ',') { i++; continue; }
                    string k = StrVal(s, ref i); Ws(s, ref i); if (i < s.Length && s[i] == ':') i++; o[k] = Val(s, ref i); }
            }
            if (c == '[') {
                var a = new List<object>(); i++;
                while (true) { Ws(s, ref i); if (i >= s.Length || s[i] == ']') { i++; return a; } if (s[i] == ',') { i++; continue; } a.Add(Val(s, ref i)); }
            }
            if (c == '"') return StrVal(s, ref i);
            int st = i; while (i < s.Length && ",}] \t\r\n".IndexOf(s[i]) < 0) i++;
            string w = s.Substring(st, i - st);
            if (w == "true") return true; if (w == "false") return false; if (w == "null") return null;
            double dv; return double.TryParse(w, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out dv) ? (object)dv : w;
        }
        static string StrVal(string s, ref int i)
        {
            var sb = new StringBuilder(); i++;
            while (i < s.Length && s[i] != '"') {
                if (s[i] == '\\' && i + 1 < s.Length) {
                    i++; char e = s[i];
                    if (e == 'n') sb.Append('\n'); else if (e == 't') sb.Append('\t');
                    else if (e == 'u' && i + 4 < s.Length) { sb.Append((char)Convert.ToInt32(s.Substring(i + 1, 4), 16)); i += 4; }
                    else sb.Append(e);
                } else sb.Append(s[i]);
                i++;
            }
            i++; return sb.ToString();
        }
        public static string Q(string s)
        {
            var sb = new StringBuilder("\"");
            foreach (char c in s ?? "") {
                if (c == '"' || c == '\\') sb.Append('\\').Append(c);
                else if (c == '\n') sb.Append("\\n");
                else if (c == '\r') { }
                else sb.Append(c);
            }
            return sb.Append('"').ToString();
        }
    }

    // ---------------------------------------------------------------- the window
    class MainForm : Form
    {
        static readonly string[] Pers = { "Shy", "Passionate", "Romantic", "Playful", "Proud", "Devoted", "Bold", "Infatuated", "Commanding", "Domineering", "Clingy", "Fickle", "Aloof", "Guilt-tripping" };
        static readonly string[] PersHelp = {
            "Shy: blushes, needs time and gentle steps. Revealing outfits put them off.",
            "Passionate: falls hard, loves closeness and says so.",
            "Romantic: dates, flowers, sweet words - the classic courtship.",
            "Playful: teases, jokes, loves surprises.",
            "Proud: wants respect; cheap gifts and pushiness offend.",
            "Devoted: loyal and steady, hurt deeply by betrayal.",
            "Bold: direct and fearless, likes a fearsome look.",
            "Infatuated: already half in love, eager and quick.",
            "Commanding: takes the lead - asks you out, proposes, leads in scenes.",
            "Domineering: expects to be courted; praise and fine gifts win them, demands and jealousy follow.",
            "Clingy: needs to hear it often, comes to you a lot, quick to jealousy, quick to forgive.",
            "Fickle: falls fast, loses interest fast when nothing new happens.",
            "Aloof: cool and slow to thaw - but when they say it, it counts double.",
            "Guilt-tripping: makes you feel guilty when you say no or leave them alone." };
        static readonly string[] Cats = { "jewelry", "flowers", "food", "books", "weapons", "clothing", "potions" };
        static readonly string[] Orients = { "straight", "bi", "gay" };

        readonly List<Profile> profiles = new List<Profile>();
        string currentFile;
        bool loading;

        TextBox tbPlugin, tbBase, tbName, tbReunion, tbConfess, tbInvite, tbPreview, tbFilter;
        ComboBox cbPers, cbLikes, cbDislikes, cbOrient;
        TrackBar trLibido; Label lbLibido, lbPersHelp, lbStatus;
        CheckBox chPoly;
        ListBox lbProfiles, lbNpcs;
        List<NpcEntry> npcs = new List<NpcEntry>();

        public MainForm()
        {
            Text = "Heartbound Profile Editor"; Width = 1060; Height = 760; StartPosition = FormStartPosition.CenterScreen;
            Font = new Font("Segoe UI", 9f); MinimumSize = new Size(900, 640);

            var menu = new MenuStrip();
            var file = new ToolStripMenuItem("File");
            file.DropDownItems.Add("New", null, (s, e) => NewFile());
            file.DropDownItems.Add("Open...", null, (s, e) => OpenFile());
            file.DropDownItems.Add("Save", null, (s, e) => Save(false));
            file.DropDownItems.Add("Save as...", null, (s, e) => Save(true));
            file.DropDownItems.Add(new ToolStripSeparator());
            file.DropDownItems.Add("Exit", null, (s, e) => Close());
            var help = new ToolStripMenuItem("Help");
            help.DropDownItems.Add("How it works", null, (s, e) => MessageBox.Show(this, HelpText, "Heartbound Profile Editor"));
            menu.Items.Add(file); menu.Items.Add(help);
            MainMenuStrip = menu;

            // left: plugin and its people
            var left = new Panel { Dock = DockStyle.Left, Width = 330, Padding = new Padding(8) };
            var lp = new Label { Text = "1. Your plugin (.esp / .esm / .esl)", Dock = DockStyle.Top, Height = 20 };
            var pr = new Panel { Dock = DockStyle.Top, Height = 28 };
            tbPlugin = new TextBox { Dock = DockStyle.Fill };
            var bPlug = new Button { Text = "Browse...", Dock = DockStyle.Right, Width = 80 };
            bPlug.Click += (s, e) => PickPlugin();
            tbPlugin.TextChanged += (s, e) => { if (!loading) Preview(); };
            pr.Controls.Add(tbPlugin); pr.Controls.Add(bPlug);
            var ln = new Label { Text = "2. Pick a person (double-click adds a profile)", Dock = DockStyle.Top, Height = 22, Padding = new Padding(0, 6, 0, 0) };
            tbFilter = new TextBox { Dock = DockStyle.Top };
            tbFilter.TextChanged += (s, e) => FillNpcs();
            lbNpcs = new ListBox { Dock = DockStyle.Fill, IntegralHeight = false, HorizontalScrollbar = true };
            lbNpcs.DoubleClick += (s, e) => AddFromNpc();
            var bAddNpc = new Button { Text = "Add profile for this person", Dock = DockStyle.Bottom, Height = 30 };
            bAddNpc.Click += (s, e) => AddFromNpc();
            left.Controls.Add(lbNpcs); left.Controls.Add(tbFilter); left.Controls.Add(ln); left.Controls.Add(pr); left.Controls.Add(lp); left.Controls.Add(bAddNpc);

            // middle: profiles in this file
            var mid = new Panel { Dock = DockStyle.Left, Width = 220, Padding = new Padding(8) };
            var lpf = new Label { Text = "Profiles in this file", Dock = DockStyle.Top, Height = 20 };
            lbProfiles = new ListBox { Dock = DockStyle.Fill, IntegralHeight = false };
            lbProfiles.SelectedIndexChanged += (s, e) => ShowProfile();
            var mb = new Panel { Dock = DockStyle.Bottom, Height = 30 };
            var bNew = new Button { Text = "New", Dock = DockStyle.Left, Width = 100 };
            bNew.Click += (s, e) => AddProfile(new Profile());
            var bDel = new Button { Text = "Remove", Dock = DockStyle.Right, Width = 100 };
            bDel.Click += (s, e) => RemoveProfile();
            mb.Controls.Add(bNew); mb.Controls.Add(bDel);
            mid.Controls.Add(lbProfiles); mid.Controls.Add(lpf); mid.Controls.Add(mb);

            // right: the profile
            var right = new TabControl { Dock = DockStyle.Fill };
            var tEdit = new TabPage("3. Character"); var tPrev = new TabPage("File preview");
            right.TabPages.Add(tEdit); right.TabPages.Add(tPrev);
            var g = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, Padding = new Padding(8), AutoScroll = true };
            g.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 120)); g.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            tbBase = new TextBox(); tbName = new TextBox();
            cbPers = Combo(Pers); cbLikes = Combo(Cats); cbDislikes = Combo(Cats); cbOrient = Combo(Orients);
            lbPersHelp = new Label { AutoSize = false, Height = 36, Dock = DockStyle.Fill, ForeColor = Color.DimGray };
            trLibido = new TrackBar { Minimum = 0, Maximum = 100, TickFrequency = 10, SmallChange = 5, LargeChange = 10, Dock = DockStyle.Fill };
            lbLibido = new Label { AutoSize = true };
            chPoly = new CheckBox { Text = "Open to sharing you with others (poly)", AutoSize = true };
            tbReunion = Multi(); tbConfess = Multi(); tbInvite = Multi();
            Row(g, "Base FormID", tbBase, "FormID of the NPC's base record, e.g. 0x000D62. Filled in when you pick a person.");
            Row(g, "Name", tbName, "Only for the log - the game keeps the NPC's own name.");
            Row(g, "Personality", cbPers, null); Row(g, "", lbPersHelp, null);
            Row(g, "Likes", cbLikes, "Favourite kind of gift."); Row(g, "Dislikes", cbDislikes, "A kind of gift they don't like.");
            var lib = new Panel { Height = 46, Dock = DockStyle.Fill }; lib.Controls.Add(trLibido); lib.Controls.Add(lbLibido); lbLibido.Dock = DockStyle.Right;
            Row(g, "Libido", lib, "0 = hardly any desire, 100 = a lot. Also decides how they take revealing outfits.");
            Row(g, "Orientation", cbOrient, "Only used when the player switches on \"NPC orientation\" in the Heartbound menu.");
            Row(g, "", chPoly, null);
            Row(g, "Reunion line", tbReunion, "Optional. Said when you come back after a long time.");
            Row(g, "Confession", tbConfess, "Optional. Their own confession of love.");
            Row(g, "Invitation", tbInvite, "Optional. With this line they can secretly invite you to their chambers.");
            tEdit.Controls.Add(g);
            tbPreview = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Both, Dock = DockStyle.Fill, Font = new Font("Consolas", 9.5f), WordWrap = false };
            tPrev.Controls.Add(tbPreview);

            lbStatus = new Label { Dock = DockStyle.Bottom, Height = 24, Padding = new Padding(8, 4, 0, 0), ForeColor = Color.DimGray };
            Controls.Add(right); Controls.Add(mid); Controls.Add(left); Controls.Add(lbStatus); Controls.Add(menu);

            foreach (Control c in new Control[] { tbBase, tbName, tbReunion, tbConfess, tbInvite }) c.TextChanged += (s, e) => Pull();
            foreach (var c in new[] { cbPers, cbLikes, cbDislikes, cbOrient }) c.SelectedIndexChanged += (s, e) => Pull();
            trLibido.ValueChanged += (s, e) => Pull();
            chPoly.CheckedChanged += (s, e) => Pull();
            NewFile();
        }

        const string HelpText =
            "This tool writes profile files for Heartbound (1.2.5 or newer).\n\n" +
            "1. Pick your plugin. The people in it are listed.\n" +
            "2. Double-click a person to add a profile for them.\n" +
            "3. Choose personality, gifts, libido and so on, and write their lines if you like.\n" +
            "4. File > Save. Save into Data\\SKSE\\Plugins\\Herzensband\\Profiles\\ (or the same path in your own mod), any file name ending in .json.\n\n" +
            "Heartbound reads the file when the game starts. Its log (Documents\\My Games\\Skyrim Special Edition\\SKSE\\HerzensbandCore.log) shows a line for each profile it took.\n" +
            "Heartbound's own people (Ysolda, Mjoll ...) keep their built-in character.";

        static ComboBox Combo(string[] items) { var c = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 220 }; c.Items.AddRange(items); return c; }
        static TextBox Multi() { return new TextBox { Multiline = true, Height = 48, Dock = DockStyle.Fill, ScrollBars = ScrollBars.Vertical }; }
        void Row(TableLayoutPanel g, string label, Control c, string hint)
        {
            g.Controls.Add(new Label { Text = label, AutoSize = true, Padding = new Padding(0, 6, 0, 0) });
            if (!(c is ComboBox) && !(c is CheckBox)) c.Dock = DockStyle.Fill;
            g.Controls.Add(c);
            if (hint != null) { g.Controls.Add(new Label()); g.Controls.Add(new Label { Text = hint, AutoSize = true, ForeColor = Color.DimGray, Margin = new Padding(3, 0, 3, 8) }); }
        }

        Profile Cur { get { return lbProfiles.SelectedIndex >= 0 && lbProfiles.SelectedIndex < profiles.Count ? profiles[lbProfiles.SelectedIndex] : null; } }

        void NewFile() { profiles.Clear(); currentFile = null; tbPlugin.Text = ""; RefreshList(-1); Status("New file."); }

        void AddProfile(Profile p) { profiles.Add(p); RefreshList(profiles.Count - 1); }
        void RemoveProfile() { int i = lbProfiles.SelectedIndex; if (i < 0) return; profiles.RemoveAt(i); RefreshList(Math.Min(i, profiles.Count - 1)); }

        void RefreshList(int sel)
        {
            loading = true;
            lbProfiles.Items.Clear(); foreach (var p in profiles) lbProfiles.Items.Add(p.ToString());
            loading = false;
            lbProfiles.SelectedIndex = sel;
            ShowProfile();
        }

        void ShowProfile()
        {
            if (loading) return;
            var p = Cur; loading = true;
            foreach (Control c in new Control[] { tbBase, tbName, cbPers, cbLikes, cbDislikes, cbOrient, trLibido, chPoly, tbReunion, tbConfess, tbInvite }) c.Enabled = p != null;
            if (p != null) {
                tbBase.Text = p.Base; tbName.Text = p.Name;
                cbPers.SelectedIndex = Math.Max(0, Array.IndexOf(Pers, p.Personality));
                cbLikes.SelectedIndex = Math.Max(0, Array.IndexOf(Cats, p.Likes));
                cbDislikes.SelectedIndex = Math.Max(0, Array.IndexOf(Cats, p.Dislikes));
                cbOrient.SelectedIndex = Math.Max(0, Array.IndexOf(Orients, p.Orientation));
                trLibido.Value = Math.Max(0, Math.Min(100, p.Libido)); chPoly.Checked = p.Poly;
                tbReunion.Text = p.Reunion.Replace("\n", "\r\n"); tbConfess.Text = p.Confess.Replace("\n", "\r\n"); tbInvite.Text = p.Invite.Replace("\n", "\r\n");
            }
            loading = false;
            Labels(); Preview();
        }

        void Pull()
        {
            if (loading) return;
            var p = Cur; if (p == null) return;
            p.Base = tbBase.Text.Trim(); p.Name = tbName.Text.Trim();
            p.Personality = (string)cbPers.SelectedItem ?? "Romantic";
            p.Likes = (string)cbLikes.SelectedItem ?? "flowers"; p.Dislikes = (string)cbDislikes.SelectedItem ?? "weapons";
            p.Orientation = (string)cbOrient.SelectedItem ?? "bi";
            p.Libido = trLibido.Value; p.Poly = chPoly.Checked;
            p.Reunion = tbReunion.Text.Replace("\r", "").Trim(); p.Confess = tbConfess.Text.Replace("\r", "").Trim(); p.Invite = tbInvite.Text.Replace("\r", "").Trim();
            int i = lbProfiles.SelectedIndex; loading = true; lbProfiles.Items[i] = p.ToString(); loading = false;
            Labels(); Preview();
        }

        void Labels()
        {
            lbLibido.Text = trLibido.Value.ToString();
            lbPersHelp.Text = cbPers.SelectedIndex >= 0 ? PersHelp[cbPers.SelectedIndex] : "";
        }

        // ---- plugin
        void PickPlugin()
        {
            using (var d = new OpenFileDialog { Filter = "Skyrim plugins (*.esp;*.esm;*.esl)|*.esp;*.esm;*.esl", Title = "Your plugin" }) {
                var data = FindData(); if (data != null) d.InitialDirectory = data;
                if (d.ShowDialog(this) != DialogResult.OK) return;
                tbPlugin.Text = Path.GetFileName(d.FileName);
                try {
                    bool loc; npcs = PluginReader.ReadNpcs(d.FileName, out loc);
                    FillNpcs();
                    Status(npcs.Count + " people in " + tbPlugin.Text + (loc ? " (localized plugin: editor IDs shown instead of names)" : ""));
                } catch (Exception ex) { npcs.Clear(); FillNpcs(); Status("Could not read the plugin: " + ex.Message); }
            }
        }

        void FillNpcs()
        {
            string f = tbFilter.Text.Trim();
            lbNpcs.BeginUpdate(); lbNpcs.Items.Clear();
            foreach (var n in npcs) if (f.Length == 0 || n.ToString().IndexOf(f, StringComparison.OrdinalIgnoreCase) >= 0) lbNpcs.Items.Add(n);
            lbNpcs.EndUpdate();
        }

        void AddFromNpc()
        {
            var n = lbNpcs.SelectedItem as NpcEntry; if (n == null) return;
            string b = string.Format("0x{0:X6}", n.LocalId);
            int have = profiles.FindIndex(p => p.Base.Equals(b, StringComparison.OrdinalIgnoreCase));
            if (have >= 0) { lbProfiles.SelectedIndex = have; Status("This person already has a profile in this file."); return; }
            AddProfile(new Profile { Base = b, Name = n.Name.Length > 0 ? n.Name : n.EditorId });
        }

        static string FindData()
        {
            foreach (var key in new[] { @"SOFTWARE\WOW6432Node\Bethesda Softworks\Skyrim Special Edition", @"SOFTWARE\Bethesda Softworks\Skyrim Special Edition" })
                try {
                    using (var k = Registry.LocalMachine.OpenSubKey(key)) {
                        var p = k != null ? k.GetValue("installed path") as string : null;
                        if (p != null && Directory.Exists(Path.Combine(p, "Data"))) return Path.Combine(p, "Data");
                    }
                } catch { }
            return null;
        }

        // ---- file
        string Build()
        {
            var sb = new StringBuilder();
            sb.Append("{\n  \"plugin\": ").Append(Json.Q(tbPlugin.Text.Trim())).Append(",\n  \"profiles\": [");
            for (int i = 0; i < profiles.Count; i++) {
                var p = profiles[i];
                sb.Append(i == 0 ? "\n" : ",\n").Append("    {\n");
                var f = new List<string> {
                    "\"base\": " + Json.Q(p.Base), "\"name\": " + Json.Q(p.Name), "\"personality\": " + Json.Q(p.Personality),
                    "\"likes\": " + Json.Q(p.Likes), "\"dislikes\": " + Json.Q(p.Dislikes), "\"libido\": " + p.Libido,
                    "\"orientation\": " + Json.Q(p.Orientation), "\"poly\": " + (p.Poly ? "true" : "false") };
                if (p.Reunion.Length > 0) f.Add("\"reunion\": " + Json.Q(p.Reunion));
                if (p.Confess.Length > 0) f.Add("\"confess\": " + Json.Q(p.Confess));
                if (p.Invite.Length > 0) f.Add("\"invite\": " + Json.Q(p.Invite));
                sb.Append("      ").Append(string.Join(",\n      ", f)).Append("\n    }");
            }
            sb.Append(profiles.Count > 0 ? "\n  ]\n}\n" : "]\n}\n");
            return sb.ToString();
        }

        void Preview() { if (tbPreview != null) tbPreview.Text = Build().Replace("\n", "\r\n"); }

        List<string> Problems()
        {
            var o = new List<string>();
            if (tbPlugin.Text.Trim().Length == 0) o.Add("No plugin is set.");
            if (profiles.Count == 0) o.Add("There is no profile yet.");
            var seen = new HashSet<uint>();
            foreach (var p in profiles) {
                uint id;
                string h = p.Base.Trim(); if (h.StartsWith("0x", StringComparison.OrdinalIgnoreCase)) h = h.Substring(2);
                if (!uint.TryParse(h, System.Globalization.NumberStyles.HexNumber, null, out id)) { o.Add(p + ": the base FormID is not a hex number."); continue; }
                if (!seen.Add(id & 0xFFFFFF)) o.Add(p + ": two profiles for the same person - only the first counts.");
                if (p.Likes == p.Dislikes) o.Add(p + ": likes and dislikes are the same - Heartbound will pick another dislike.");
            }
            return o;
        }

        void Save(bool asNew)
        {
            var pr = Problems();
            if (pr.Count > 0 && MessageBox.Show(this, string.Join("\n", pr) + "\n\nSave anyway?", "Check", MessageBoxButtons.YesNo, MessageBoxIcon.Warning) != DialogResult.Yes) return;
            string path = currentFile;
            if (asNew || path == null) {
                using (var d = new SaveFileDialog { Filter = "Heartbound profile (*.json)|*.json", FileName = Path.GetFileNameWithoutExtension(tbPlugin.Text.Trim().Length > 0 ? tbPlugin.Text.Trim() : "MyProfiles") + ".json" }) {
                    var data = FindData();
                    if (data != null) { var dir = Path.Combine(data, @"SKSE\Plugins\Herzensband\Profiles"); d.InitialDirectory = Directory.Exists(dir) ? dir : data; }
                    if (d.ShowDialog(this) != DialogResult.OK) return;
                    path = d.FileName;
                }
            }
            File.WriteAllText(path, Build().Replace("\n", "\r\n"), new UTF8Encoding(false));
            currentFile = path; Status("Saved: " + path);
        }

        void OpenFile()
        {
            using (var d = new OpenFileDialog { Filter = "Heartbound profile (*.json)|*.json" }) {
                var data = FindData();
                if (data != null) { var dir = Path.Combine(data, @"SKSE\Plugins\Herzensband\Profiles"); if (Directory.Exists(dir)) d.InitialDirectory = dir; }
                if (d.ShowDialog(this) != DialogResult.OK) return;
                try {
                    var root = Json.Parse(File.ReadAllText(d.FileName, Encoding.UTF8)) as Dictionary<string, object>;
                    if (root == null) throw new Exception("not a JSON object");
                    profiles.Clear();
                    loading = true; tbPlugin.Text = S(root, "plugin"); loading = false;
                    var list = root.ContainsKey("profiles") ? root["profiles"] as List<object> : new List<object> { root };
                    foreach (var o in list.OfType<Dictionary<string, object>>()) {
                        var p = new Profile {
                            Base = S(o, "base"), Name = S(o, "name"), Personality = Match(Pers, S(o, "personality"), "Romantic"),
                            Likes = Match(Cats, S(o, "likes"), "flowers"), Dislikes = Match(Cats, S(o, "dislikes"), "weapons"),
                            Orientation = Match(Orients, S(o, "orientation"), "bi"), Reunion = S(o, "reunion"), Confess = S(o, "confess"), Invite = S(o, "invite") };
                        object v;
                        if (o.TryGetValue("libido", out v) && v is double) p.Libido = (int)(double)v;
                        if (o.TryGetValue("poly", out v) && v is bool) p.Poly = (bool)v;
                        profiles.Add(p);
                    }
                    currentFile = d.FileName; RefreshList(profiles.Count > 0 ? 0 : -1);
                    Status("Opened " + d.FileName + " - " + profiles.Count + " profiles. Pick the plugin again to see its people.");
                } catch (Exception ex) { Status("Could not open: " + ex.Message); }
            }
        }

        static string S(Dictionary<string, object> o, string k) { object v; return o.TryGetValue(k, out v) && v != null ? Convert.ToString(v, System.Globalization.CultureInfo.InvariantCulture) : ""; }
        static string Match(string[] list, string v, string def)
        {
            if (v.Length < 3) return def;
            string l = v.ToLowerInvariant(); string pre = l.Substring(0, Math.Min(4, l.Length));
            foreach (var x in list) if (x.ToLowerInvariant().StartsWith(pre)) return x;
            if (l.StartsWith("hetero")) return "straight"; if (l.StartsWith("homo") || l.StartsWith("lesb")) return "gay";
            return def;
        }

        void Status(string s) { lbStatus.Text = s; }

        [STAThread]
        static void Main() { Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false); Application.Run(new MainForm()); }
    }
}
