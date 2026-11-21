#!/usr/bin/env python3
"""Fetch official bundled AHC inputs without compiling generators.

Examples:
  python3 scripts/fetch_inputs.py
  python3 scripts/fetch_inputs.py --problems ahc002 ahc025 --limit 100

Existing data/ inputs are reused read-only. New samples default to
corpus-samples/. ZIP caches default outside the deliverable directory.
"""
from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from datetime import datetime, timezone
import hashlib
from html.parser import HTMLParser
import json
from pathlib import Path, PurePosixPath
import re
import stat
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request
import zipfile

ROOT = Path(__file__).resolve().parents[1]
INPUT_DIR_NAMES = {"in", "input", "inputs", "input_data", "input-data"}


class SizeLimitError(RuntimeError):
    pass


class Links(HTMLParser):
    def __init__(self):
        super().__init__()
        self.urls = []

    def handle_starttag(self, tag, attrs):
        if tag == "a":
            self.urls.extend(value for key, value in attrs if key == "href" and value)


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat()


def hash_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def accepted_zip_url(url: str) -> bool:
    parsed = urllib.parse.urlsplit(url)
    basename = parsed.path.rsplit("/", 1)[-1].lower()
    return (parsed.scheme == "https" and parsed.hostname == "img.atcoder.jp"
            and basename.endswith(".zip") and "windows" not in basename
            and not re.search(r"(?:^|[_-])seeds?(?:[_-]|\.)", basename))


def task_archive_urls(task_url: str, timeout: float) -> list[str]:
    parsed = urllib.parse.urlsplit(task_url)
    if parsed.scheme != "https" or parsed.hostname != "atcoder.jp":
        raise ValueError("task URL must be an official HTTPS atcoder.jp page")
    request = urllib.request.Request(task_url, headers={"User-Agent": "AHC-Corpus-Research/0.1"})
    with urllib.request.urlopen(request, timeout=timeout) as response:
        body = response.read(8 * 1024 * 1024 + 1)
    if len(body) > 8 * 1024 * 1024:
        raise SizeLimitError("task page exceeds 8MiB")
    parser = Links()
    parser.feed(body.decode("utf-8"))
    urls = [urllib.parse.urljoin(task_url, url) for url in parser.urls]
    return list(dict.fromkeys(url for url in urls if accepted_zip_url(url)))


def obtain_archive(contest: str, url: str, cache: Path, max_bytes: int, timeout: float) -> dict:
    if not accepted_zip_url(url):
        raise ValueError("not an accepted official normal input/tool archive URL")
    key = hashlib.sha256(url.encode()).hexdigest()[:16]
    path = cache / f"{contest}-{key}.zip"
    cached = path.is_file()
    if not cached:
        request = urllib.request.Request(url, headers={"User-Agent": "AHC-Corpus-Research/0.1"})
        partial = None
        try:
            with urllib.request.urlopen(request, timeout=timeout) as response:
                final = urllib.parse.urlsplit(response.geturl())
                if final.scheme != "https" or final.hostname != "img.atcoder.jp":
                    raise ValueError("archive redirected outside official image host")
                length = response.headers.get("Content-Length")
                if length and int(length) > max_bytes:
                    raise SizeLimitError(f"archive exceeds size limit ({length} bytes)")
                with tempfile.NamedTemporaryFile(dir=cache, suffix=".partial", delete=False) as target:
                    partial = Path(target.name)
                    total = 0
                    while True:
                        chunk = response.read(1024 * 1024)
                        if not chunk:
                            break
                        total += len(chunk)
                        if total > max_bytes:
                            raise SizeLimitError(f"archive exceeded size limit while downloading ({max_bytes} bytes)")
                        target.write(chunk)
            partial.replace(path)
            partial = None
        finally:
            if partial is not None:
                partial.unlink(missing_ok=True)
    if path.stat().st_size > max_bytes:
        raise SizeLimitError("cached archive exceeds current size limit")
    return {"url": url, "archive_sha256": hash_file(path), "archive_size_bytes": path.stat().st_size,
            "used_cached_archive": cached, "cache_path": str(path)}


def candidate_input(info: zipfile.ZipInfo) -> bool:
    raw = info.filename
    if info.is_dir() or "\\" in raw or "\x00" in raw:
        return False
    path = PurePosixPath(raw)
    if path.is_absolute() or ".." in path.parts:
        return False
    mode = info.external_attr >> 16
    if stat.S_ISLNK(mode) or info.flag_bits & 1:
        return False
    return bool(re.fullmatch(r"\d+\.txt", path.name, flags=re.I)
                and any(part.lower() in INPUT_DIR_NAMES for part in path.parts[:-1])
                and not any(part.lower() in {"out", "output", "outputs"} for part in path.parts[:-1]))


def existing_data_record(contest: str, data: Path) -> dict | None:
    folder = data / contest
    cases = sorted(folder.glob("*.txt")) if folder.is_dir() else []
    if not cases:
        return None
    metadata_path = folder / "provenance.json"
    metadata = {}
    if metadata_path.is_file():
        metadata = json.loads(metadata_path.read_text())
    return {"status": "reused_existing_data", "available_case_count": len(cases),
            "existing_data_directory": str(folder.relative_to(ROOT)) if folder.is_relative_to(ROOT) else str(folder),
            "source_url": metadata.get("source_url"), "archive_sha256": metadata.get("archive_sha256"),
            "provenance_path": str(metadata_path.relative_to(ROOT)) if metadata_path.is_relative_to(ROOT) else str(metadata_path),
            "extracted": [], "note": "Existing data bytes and metadata were left unchanged; no archive downloaded."}


def acquire(record: dict, args) -> dict:
    contest = record["contest_id"]
    result = {"contest_id": contest, "task_url": record.get("task_url"), "checked_at_utc": utc_now(),
              "requested_case_limit": args.limit, "archives": [], "extracted": []}
    existing = existing_data_record(contest, args.data)
    if existing:
        result.update(existing)
        return result
    urls = list(dict.fromkeys(url for url in record.get("tool_urls", []) if accepted_zip_url(url)))
    attempted = set()
    page_resolved = False
    while True:
        for url in urls:
            if url in attempted:
                continue
            attempted.add(url)
            archive_record = {"url": url}
            try:
                archive = obtain_archive(contest, url, args.cache, args.max_bytes, args.timeout)
                path = Path(archive.pop("cache_path"))
                archive_record.update(archive)
                with zipfile.ZipFile(path) as zip_input:
                    candidates = sorted((info for info in zip_input.infolist() if candidate_input(info)),
                                        key=lambda info: (int(PurePosixPath(info.filename).stem), info.filename))
                    archive_record["available_case_count"] = len(candidates)
                    if not candidates:
                        archive_record["status"] = "no_bundled_inputs"
                        result["archives"].append(archive_record)
                        continue
                    selected = candidates[:args.limit]
                    destination = args.output / contest
                    destination.mkdir(parents=True, exist_ok=True)
                    errors = []
                    for info in selected:
                        if info.file_size > args.max_case_bytes:
                            errors.append({"member": info.filename, "error": "input exceeds per-file limit"})
                            continue
                        # Never extract archive paths directly: only a numeric basename
                        # accepted by candidate_input can become a local destination.
                        basename = PurePosixPath(info.filename).name
                        body = zip_input.read(info)
                        body.decode("utf-8")
                        digest = hashlib.sha256(body).hexdigest()
                        target = destination / basename
                        already_present = target.exists()
                        if already_present and hash_file(target) != digest:
                            errors.append({"member": info.filename, "error": "existing sample differs; preserved unchanged"})
                            continue
                        if not already_present:
                            # Exclusive creation also preserves bytes if another run races.
                            with target.open("xb") as stream:
                                stream.write(body)
                        result["extracted"].append({"filename": basename, "archive_member": info.filename,
                                                    "sha256": digest, "size_bytes": len(body),
                                                    "already_present": already_present})
                    archive_record["status"] = "inputs_available"
                    if errors:
                        archive_record["extraction_errors"] = errors
                    result["archives"].append(archive_record)
                    result.update({"status": "sampled_official_inputs" if not errors else "partial_samples",
                                   "source_url": url, "archive_sha256": archive_record["archive_sha256"],
                                   "available_case_count": len(candidates), "extracted_case_count": len(result["extracted"]),
                                   "sample_directory": str(destination.relative_to(ROOT)) if destination.is_relative_to(ROOT) else str(destination)})
                    return result
            except SizeLimitError as exc:
                archive_record.update(status="size_limit", error=str(exc))
            except (OSError, ValueError, RuntimeError, zipfile.BadZipFile, urllib.error.URLError) as exc:
                archive_record.update(status="download_or_archive_error", error=f"{type(exc).__name__}: {exc}")
            result["archives"].append(archive_record)
        if page_resolved:
            break
        # Tools-only ZIPs may lack input files. Resolve every official task ZIP
        # link once to discover a separate input archive (e.g. early contests).
        page_resolved = True
        try:
            resolved = task_archive_urls(record["task_url"], args.timeout)
            result["task_page_resolved"] = True
            urls = [url for url in resolved if url not in attempted]
        except (OSError, ValueError, RuntimeError, urllib.error.URLError) as exc:
            result["task_page_error"] = f"{type(exc).__name__}: {exc}"
            urls = []
        if not urls:
            break
    statuses = [item["status"] for item in result["archives"]]
    result["available_case_count"] = 0
    result["status"] = ("no_bundled_inputs" if statuses and all(status == "no_bundled_inputs" for status in statuses)
                        else "not_available_within_size_limit" if "size_limit" in statuses
                        else "unavailable_or_error")
    result["note"] = "No inputs extracted. This does not imply that the contest lacks an official generator."
    return result


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--catalog", type=Path, default=ROOT / "catalog/catalog.json")
    parser.add_argument("--problems", nargs="+", help="Contest IDs, optionally comma-separated; default all catalog entries")
    parser.add_argument("--limit", type=int, default=3, help="Maximum new input files per contest")
    parser.add_argument("--output", type=Path, default=ROOT / "corpus-samples")
    parser.add_argument("--data", type=Path, default=ROOT / "data", help="Existing input directory, reused read-only")
    parser.add_argument("--cache", type=Path, default=ROOT.parent / "ahc-archive-cache")
    parser.add_argument("--workers", type=int, default=4)
    parser.add_argument("--max-mb", type=float, default=30, help="Maximum compressed ZIP size")
    parser.add_argument("--max-case-mb", type=float, default=2, help="Maximum uncompressed bytes in an individual input")
    parser.add_argument("--timeout", type=float, default=30, help="Network socket timeout in seconds")
    args = parser.parse_args()
    if args.limit < 1 or args.workers < 1 or args.max_mb <= 0 or args.max_case_mb <= 0:
        parser.error("limits and workers must be positive")
    for field in ("catalog", "output", "data", "cache"):
        setattr(args, field, getattr(args, field).resolve())
    args.max_bytes = int(args.max_mb * 1024 * 1024)
    args.max_case_bytes = int(args.max_case_mb * 1024 * 1024)
    args.output.mkdir(parents=True, exist_ok=True)
    args.cache.mkdir(parents=True, exist_ok=True)
    catalog = json.loads(args.catalog.read_text())
    records = catalog["contests"] if isinstance(catalog, dict) else catalog
    if args.problems:
        requested = {part.lower() for item in args.problems for part in item.split(",")}
        known = {record["contest_id"] for record in records}
        if requested - known:
            parser.error("unknown contests: " + ", ".join(sorted(requested - known)))
        records = [record for record in records if record["contest_id"] in requested]
    manifest_path = args.output / "manifest.json"
    previous = json.loads(manifest_path.read_text()) if manifest_path.is_file() else {}
    results = {item["contest_id"]: item for item in previous.get("contests", [])}
    with ThreadPoolExecutor(max_workers=args.workers) as pool:
        jobs = {pool.submit(acquire, record, args): record["contest_id"] for record in records}
        for job in as_completed(jobs):
            contest = jobs[job]
            try:
                result = job.result()
            except Exception as exc:
                result = {"contest_id": contest, "status": "unexpected_error", "error": f"{type(exc).__name__}: {exc}"}
            results[contest] = result
            print(json.dumps({"contest": contest, "status": result["status"], "available": result.get("available_case_count", 0), "extracted": len(result.get("extracted", []))}), flush=True)
    counts = {}
    for item in results.values():
        counts[item["status"]] = counts.get(item["status"], 0) + 1
    manifest = {"schema_version": 1, "updated_at_utc": utc_now(), "catalog_scope": catalog.get("scope") if isinstance(catalog, dict) else None,
                "purpose": "Official local-test input availability; acquisition is not solver implementation or benchmark coverage.",
                "latest_requested_problems": [record["contest_id"] for record in records], "latest_limit": args.limit,
                "max_archive_bytes": args.max_bytes, "status_counts": counts,
                "contests": [results[key] for key in sorted(results)]}
    temporary = manifest_path.with_suffix(".json.partial")
    temporary.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n")
    temporary.replace(manifest_path)
    print(json.dumps({"manifest": str(manifest_path), "status_counts": counts}), flush=True)


if __name__ == "__main__":
    main()
