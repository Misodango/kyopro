> Git版には、このコーパスの説明とメタデータを含めています。全入力ファイルは含めていません。取得・生成方法は上位のREADMEを参照してください。

# Official input corpus samples

This directory contains a small number of **official bundled local-test
inputs** for contests without a full local dataset under `data/`. It is an
acquisition corpus, not a claim that all these contests have working adapters
or benchmark results.

`manifest.json` records each contest's acquisition status, official source
URL, archive SHA-256 when downloaded, count of bundled input members, and
hashes of the selected extracted input files. Existing datasets under `data/`
are recorded as `reused_existing_data`; their files and metadata are not
modified or duplicated.

## Fetch or expand a dataset

From the project directory:

```bash
python3 scripts/fetch_inputs.py --problems ahc002 ahc025 --limit 100
```

Omit `--problems` to process the full catalog. The default `--limit 3` keeps the
initial corpus small. Files go to `corpus-samples/ahcNNN/` by default. Supply
`--output PATH` to choose another output directory. Existing destination files
are preserved; a differing existing file produces an explicit conflict in the
manifest rather than being overwritten.

The script uses `catalog/catalog.json` and can resolve additional normal ZIP
links directly from each official task page if the initially listed tools
archive does not contain input files. No manually pasted download URL is
required. It uses only Python's standard library.

Full downloaded archives are cached outside the deliverable directory in
`../ahc-archive-cache/`. Change this with `--cache PATH`. The default limits
are 30 MiB per compressed archive and 2 MiB per extracted input. The script
does not extract source code, executables, symlinks, arbitrary paths, or the
contents of Windows tool archives. It selects only numeric `.txt` filenames
under recognized input directories and checks their UTF-8 encoding.

## Interpreting availability

- `sampled_official_inputs`: the archive contained inputs and the selected
  sample files were extracted successfully.
- `reused_existing_data`: the existing local input dataset was preserved and
  its provenance referenced.
- `no_bundled_inputs`: the inspected archive(s) had no recognizable input
  members. An official generator may still be available in the tools.
- `not_available_within_size_limit`: an archive exceeded the configured
  compressed-size cap; no claim of general unavailability follows.
- Other error or partial statuses retain their specific diagnostic details.

Archive member counts are reported as observed; they are not assumed to be
100. Official local-test cases are distinct from a claim of access to hidden
contest evaluation cases.

For interactive or partially observed contests, a bundled tester input can
contain information that the contestant program is not permitted to see. A
future adapter must run through the corresponding tester protocol and expose
only the official observations to its policy. Merely loading the complete
tester input into an optimizer would not be a faithful benchmark.
