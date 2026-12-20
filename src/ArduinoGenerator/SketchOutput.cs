using System;
using System.Collections.Generic;
using System.IO;

namespace PFC_Final
{
    // Keep staging and backups on the destination filesystem so moves are renames.
    internal sealed class SketchOutput : IDisposable
    {
        private readonly string output;
        private readonly string staging;
        private bool cleanUp = true;

        public SketchOutput(string output)
        {
            this.output = output;
            string parent = Directory.Exists(output) ? output : Path.GetDirectoryName(output);
            staging = Path.Combine(parent, ".sc-stage-" + Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(staging);
        }

        public List<string> WrittenFiles { get; } = new();

        public Stream Create(string file)
        {
            WrittenFiles.Add(Path.Combine(output, file));
            return File.Create(Path.Combine(staging, file));
        }

        public void Write(string file, string content)
        {
            using var writer = new StreamWriter(Create(file));
            writer.Write(content);
        }

        public void Publish()
        {
            if (!Directory.Exists(output))
            {
                Directory.Move(staging, output);
                cleanUp = false;
                return;
            }

            // Leave unrelated files in place. Include old sketch names in the same
            // transaction as replacements, even for case-only renames.
            var backup = Directory.CreateDirectory(Path.Combine(staging, "backup")).FullName;
            var moves = new Stack<(string From, string To)>();
            void Move(string from, string to)
            {
                File.Move(from, to);
                moves.Push((from, to));
            }

            try
            {
                foreach (string file in Directory.GetFiles(output))
                {
                    if (Path.GetExtension(file).Equals(".ino", StringComparison.OrdinalIgnoreCase))
                        Move(file, Path.Combine(backup, Path.GetFileName(file)));
                }
                foreach (string file in Directory.GetFiles(staging))
                {
                    string name = Path.GetFileName(file);
                    string destination = Path.Combine(output, name);
                    if (File.Exists(destination)) Move(destination, Path.Combine(backup, name));
                    Move(file, destination);
                }
            }
            catch (Exception publicationError)
            {
                // If the filesystem also fails during rollback, retain the originals for recovery.
                var errors = new List<Exception> { publicationError };
                while (moves.TryPop(out var move))
                {
                    try { File.Move(move.To, move.From); }
                    catch (Exception error) { errors.Add(error); }
                }
                if (errors.Count > 1)
                {
                    cleanUp = false;
                    throw new AggregateException($"Could not restore all sketch files. Backups retained in {backup}.", errors);
                }
                throw;
            }
        }

        public void Dispose()
        {
            if (cleanUp) Directory.Delete(staging, recursive: true);
        }
    }
}
