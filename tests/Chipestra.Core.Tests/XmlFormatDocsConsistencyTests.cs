// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using Xunit;

namespace Chipestra.Core.Tests
{
    /// <summary>
    /// docs/xml-format.md (English) and docs/xml-format.ja.md (Japanese) must stay in step: the same chapters in the
    /// same order, and the same element, attribute and value names (the names are not translated).
    /// </summary>
    public class XmlFormatDocsConsistencyTests
    {
        private static string? FindDoc(string fileName)
        {
            for (var dir = new DirectoryInfo(AppContext.BaseDirectory); dir != null; dir = dir.Parent)
            {
                string candidate = Path.Combine(dir.FullName, "docs", fileName);
                if (File.Exists(candidate))
                {
                    return candidate;
                }
            }
            return null;
        }

        private static string[] Lines(string fileName)
        {
            string? path = FindDoc(fileName);
            Assert.True(path != null, "docs/" + fileName + " was not found above the test binary");
            return File.ReadAllLines(path!);
        }

        private static IEnumerable<(string Line, bool InCode)> WithFenceState(string[] lines)
        {
            bool inCode = false;
            foreach (string line in lines)
            {
                if (line.StartsWith("```", StringComparison.Ordinal))
                {
                    inCode = !inCode;
                    yield return (line, true);
                    continue;
                }
                yield return (line, inCode);
            }
        }

        /// <summary>The headings (outside code blocks) as "level number", for example "2 4a" or "3 -" for one without a number.</summary>
        internal static List<string> Headings(string[] lines)
        {
            var result = new List<string>();
            var number = new Regex(@"^(#{1,6}) +(\d+[a-z]?)\.");
            foreach ((string line, bool inCode) in WithFenceState(lines))
            {
                if (inCode || !line.StartsWith("#", StringComparison.Ordinal))
                {
                    continue;
                }
                Match m = number.Match(line);
                int level = line.TakeWhile(c => c == '#').Count();
                result.Add(level + " " + (m.Success ? m.Groups[2].Value : "-"));
            }
            return result;
        }

        /// <summary>The names in `code spans` and the names written as name="..." in the code blocks.</summary>
        internal static SortedSet<string> Names(string[] lines)
        {
            var names = new SortedSet<string>(StringComparer.Ordinal);
            var span = new Regex(@"`([A-Za-z_][A-Za-z0-9_]*)`");
            var attribute = new Regex(@"(?<![A-Za-z0-9_])([a-z][a-z0-9_]*)=""");
            var element = new Regex(@"<([a-z][a-z0-9_]*)[ />]");
            foreach ((string line, bool inCode) in WithFenceState(lines))
            {
                if (inCode)
                {
                    foreach (Match m in attribute.Matches(line)) names.Add(m.Groups[1].Value);
                    foreach (Match m in element.Matches(line)) names.Add(m.Groups[1].Value);
                }
                else
                {
                    foreach (Match m in span.Matches(line)) names.Add(m.Groups[1].Value);
                }
            }
            return names;
        }

        [Fact]
        public void EnglishAndJapaneseManualsHaveTheSameChapters()
        {
            List<string> english = Headings(Lines("xml-format.md"));
            List<string> japanese = Headings(Lines("xml-format.ja.md"));
            Assert.Equal(english.Count, japanese.Count);
            Assert.Equal(english, japanese);
        }

        [Fact]
        public void EnglishAndJapaneseManualsNameTheSameElementsAndAttributes()
        {
            SortedSet<string> english = Names(Lines("xml-format.md"));
            SortedSet<string> japanese = Names(Lines("xml-format.ja.md"));
            string[] onlyEnglish = english.Except(japanese).ToArray();
            string[] onlyJapanese = japanese.Except(english).ToArray();
            Assert.True(onlyEnglish.Length == 0 && onlyJapanese.Length == 0,
                "names only in the English manual: [" + string.Join(", ", onlyEnglish) + "]; names only in the Japanese manual: [" + string.Join(", ", onlyJapanese) + "]");
        }

        [Fact]
        public void EachManualLinksToTheOther()
        {
            string english = string.Join("\n", Lines("xml-format.md").Take(8));
            string japanese = string.Join("\n", Lines("xml-format.ja.md").Take(8));
            Assert.Contains("(xml-format.ja.md)", english);
            Assert.Contains("(xml-format.md)", japanese);
        }
    }
}
