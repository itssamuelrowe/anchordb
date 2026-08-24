import { useCallback, useEffect, useRef, useState } from "react";
import Box from "@mui/material/Box";
import Button from "@mui/material/Button";
import Typography from "@mui/material/Typography";
import Chip from "@mui/material/Chip";
import Tooltip from "@mui/material/Tooltip";
import IconButton from "@mui/material/IconButton";
import Table from "@mui/material/Table";
import TableBody from "@mui/material/TableBody";
import TableCell from "@mui/material/TableCell";
import TableContainer from "@mui/material/TableContainer";
import TableHead from "@mui/material/TableHead";
import TableRow from "@mui/material/TableRow";
import PlayArrowIcon from "@mui/icons-material/PlayArrowRounded";
import DeleteOutlineIcon from "@mui/icons-material/DeleteOutlineRounded";
import TableRowsIcon from "@mui/icons-material/TableRowsRounded";
import DataObjectIcon from "@mui/icons-material/DataObjectRounded";
import HistoryIcon from "@mui/icons-material/HistoryRounded";
import ContentCopyIcon from "@mui/icons-material/ContentCopyRounded";
import CircularProgress from "@mui/material/CircularProgress";
import { client } from "../api";
import JsonTree from "../components/JsonTree";

// ---------------------------------------------------------------------------
// db mini-library
// ---------------------------------------------------------------------------

const db = {
  insert:     (doc: Record<string, unknown>) => client.insert(doc as never).then((r) => r.data),
  findById:   (id: string) => client.getById(id).then((r) => r.data),
  query:      (filter: Record<string, unknown> = {}, pipeline: unknown[] = []) =>
                client.query({ filter, pipeline: pipeline.length ? pipeline : undefined }).then((r) => r.data),
  update:     (id: string, spec: Record<string, unknown>) => client.update(id, spec).then((r) => r.data),
  deleteOne:  (id: string) => client.deleteOne(id).then((r) => r.data),
  deleteMany: (filter: Record<string, unknown>) => client.deleteMany({ filter }).then((r) => r.data),
  compact:    () => client.compact().then((r) => r.data),
};

// ---------------------------------------------------------------------------
// Types
// ---------------------------------------------------------------------------

interface RunResult {
  id:      string;
  script:  string;
  data:    unknown;
  error:   string | null;
  ms:      number;
  ts:      Date;
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

function flattenKeys(docs: Record<string, unknown>[]): string[] {
  const keys = new Set<string>();
  for (const doc of docs) Object.keys(doc).forEach((k) => keys.add(k));
  const arr = Array.from(keys);
  const idx = arr.indexOf("_id");
  if (idx > 0) { arr.splice(idx, 1); arr.unshift("_id"); }
  return arr;
}

function renderCell(value: unknown): React.ReactNode {
  if (value === null || value === undefined)
    return <span style={{ color: "#8B949E", fontStyle: "italic" }}>null</span>;
  if (typeof value === "boolean")
    return <Chip label={String(value)} size="small"
      sx={{ bgcolor: value ? "rgba(63,185,80,0.15)" : "rgba(248,81,73,0.15)",
            color: value ? "#3FB950" : "#F85149", fontFamily: "monospace" }} />;
  if (typeof value === "object")
    return <Typography component="span" sx={{ fontFamily: "monospace", fontSize: "0.75rem", color: "#8B949E" }}>
      {JSON.stringify(value)}
    </Typography>;
  return <span>{String(value)}</span>;
}

// ---------------------------------------------------------------------------
// Sub-components
// ---------------------------------------------------------------------------

const MONO = '"JetBrains Mono", "Fira Code", ui-monospace, monospace';

function ResultView({ result }: { result: RunResult }) {
  const [view, setView] = useState<"table" | "tree">("table");
  const { data, error, ms } = result;

  const isDocArray = Array.isArray(data) && data.length > 0 && typeof data[0] === "object" && data[0] !== null;

  return (
    <Box sx={{ mb: 2, border: "1px solid #21262D", borderRadius: 1, overflow: "hidden" }}>
      {/* Result header */}
      <Box sx={{
        display: "flex", alignItems: "center", gap: 1,
        px: 2, py: 0.75, bgcolor: "#161B22",
        borderBottom: "1px solid #21262D",
      }}>
        <Typography sx={{ fontFamily: MONO, fontSize: "0.72rem", color: "#8B949E", flex: 1 }}>
          {result.ts.toLocaleTimeString("en-GB", { hour12: false })}
          <span style={{ marginLeft: 12, color: "#484F58" }}>·</span>
          <span style={{ marginLeft: 12 }}>{ms} ms</span>
          {Array.isArray(data) && (
            <>
              <span style={{ marginLeft: 12, color: "#484F58" }}>·</span>
              <span style={{ marginLeft: 12, color: "#3FB950" }}>{data.length} document{data.length !== 1 ? "s" : ""}</span>
            </>
          )}
        </Typography>

        {error && <Chip label="error" size="small" sx={{ bgcolor: "rgba(248,81,73,0.15)", color: "#F85149" }} />}

        {isDocArray && (
          <Box sx={{ display: "flex", gap: 0.5 }}>
            <Tooltip title="Table view">
              <IconButton size="small" onClick={() => setView("table")}
                sx={{ color: view === "table" ? "#4ADE80" : "#484F58", p: 0.5 }}>
                <TableRowsIcon sx={{ fontSize: 16 }} />
              </IconButton>
            </Tooltip>
            <Tooltip title="JSON tree">
              <IconButton size="small" onClick={() => setView("tree")}
                sx={{ color: view === "tree" ? "#4ADE80" : "#484F58", p: 0.5 }}>
                <DataObjectIcon sx={{ fontSize: 16 }} />
              </IconButton>
            </Tooltip>
          </Box>
        )}

        <Tooltip title="Copy result">
          <IconButton size="small" onClick={() => navigator.clipboard.writeText(JSON.stringify(data, null, 2))}
            sx={{ color: "#484F58", p: 0.5, "&:hover": { color: "#8B949E" } }}>
            <ContentCopyIcon sx={{ fontSize: 14 }} />
          </IconButton>
        </Tooltip>
      </Box>

      {/* Result body */}
      {error ? (
        <Box sx={{ px: 2, py: 1.5, fontFamily: MONO, fontSize: "0.8rem", color: "#F85149" }}>
          {error}
        </Box>
      ) : data === undefined || data === null ? (
        <Box sx={{ px: 2, py: 1.5 }}>
          <Typography sx={{ fontFamily: MONO, fontSize: "0.8rem", color: "#8B949E", fontStyle: "italic" }}>
            undefined
          </Typography>
        </Box>
      ) : isDocArray && view === "table" ? (
        <TableContainer sx={{ maxHeight: 360 }}>
          <Table size="small" stickyHeader>
            <TableHead>
              <TableRow>
                {flattenKeys(data as Record<string, unknown>[]).map((c) => (
                  <TableCell key={c}>{c}</TableCell>
                ))}
              </TableRow>
            </TableHead>
            <TableBody>
              {(data as Record<string, unknown>[]).map((doc, i) => (
                <TableRow key={i} hover sx={{ "&:hover": { bgcolor: "rgba(255,255,255,0.03)" } }}>
                  {flattenKeys(data as Record<string, unknown>[]).map((c) => (
                    <TableCell key={c}>{renderCell(doc[c])}</TableCell>
                  ))}
                </TableRow>
              ))}
            </TableBody>
          </Table>
        </TableContainer>
      ) : (
        <JsonTree data={data} />
      )}
    </Box>
  );
}

// ---------------------------------------------------------------------------
// History sidebar entry
// ---------------------------------------------------------------------------

function HistoryEntry({
  result, active, onClick,
}: { result: RunResult; active: boolean; onClick: () => void }) {
  const preview = result.script.trim().split("\n").find((l) => l.trim() && !l.trim().startsWith("//")) ?? result.script.trim();
  return (
    <Box
      onClick={onClick}
      sx={{
        px: 1.5, py: 1, cursor: "pointer", borderRadius: 1,
        bgcolor: active ? "rgba(74,222,128,0.08)" : "transparent",
        border: "1px solid", borderColor: active ? "rgba(74,222,128,0.25)" : "transparent",
        "&:hover": { bgcolor: active ? "rgba(74,222,128,0.08)" : "rgba(255,255,255,0.04)" },
        mb: 0.5,
      }}
    >
      <Typography sx={{ fontFamily: MONO, fontSize: "0.72rem", color: "#8B949E", mb: 0.25 }}>
        {result.ts.toLocaleTimeString("en-GB", { hour12: false })}
        {result.error && <span style={{ color: "#F85149", marginLeft: 8 }}>✕</span>}
        {!result.error && <span style={{ color: "#3FB950", marginLeft: 8 }}>✓</span>}
        <span style={{ marginLeft: 8, color: "#484F58" }}>{result.ms} ms</span>
      </Typography>
      <Typography sx={{
        fontFamily: MONO, fontSize: "0.72rem", color: "#8B949E",
        overflow: "hidden", textOverflow: "ellipsis", whiteSpace: "nowrap",
      }}>
        {preview}
      </Typography>
    </Box>
  );
}

// ---------------------------------------------------------------------------
// Default script
// ---------------------------------------------------------------------------

const DEFAULT_SCRIPT = `// Available: db.insert · db.findById · db.query · db.update · db.deleteOne · db.deleteMany · db.compact
// Ctrl+Enter to run

await db.insert({ _id: "user:1", name: "Alice", age: 30, role: "admin" });
await db.insert({ _id: "user:2", name: "Bob",   age: 25, role: "viewer" });

return await db.query({ _id: { $gte: "user:", $lt: "user;" } });
`;

// ---------------------------------------------------------------------------
// Main component
// ---------------------------------------------------------------------------

export default function ConsolePage() {
  const [script,  setScript]  = useState(DEFAULT_SCRIPT);
  const [results, setResults] = useState<RunResult[]>([]);
  const [running, setRunning] = useState(false);
  const [activeId, setActiveId] = useState<string | null>(null);
  const [showHistory, setShowHistory] = useState(true);
  const resultsEndRef = useRef<HTMLDivElement>(null);

  // Scroll results to bottom when new result added
  useEffect(() => {
    if (resultsEndRef.current)
      resultsEndRef.current.scrollIntoView({ behavior: "smooth" });
  }, [results.length]);

  const run = useCallback(async () => {
    setRunning(true);
    const t0 = performance.now();
    const id = crypto.randomUUID();

    const origLog   = console.log;
    const origWarn  = console.warn;
    const origError = console.error;
    const logs: unknown[][] = [];
    console.log   = (...a) => { logs.push(a); origLog(...a); };
    console.warn  = (...a) => { logs.push(a); origWarn(...a); };
    console.error = (...a) => { logs.push(a); origError(...a); };

    try {
      // eslint-disable-next-line @typescript-eslint/no-implied-eval
      const fn = new Function("db", `return (async () => { ${script} })()`);
      const data = await fn(db);
      const ms = Math.round(performance.now() - t0);
      const entry: RunResult = { id, script, data, error: null, ms, ts: new Date() };
      setResults((prev) => [...prev, entry]);
      setActiveId(id);
    } catch (e: unknown) {
      const ms = Math.round(performance.now() - t0);
      const entry: RunResult = {
        id, script, data: null,
        error: e instanceof Error ? e.message : String(e),
        ms, ts: new Date(),
      };
      setResults((prev) => [...prev, entry]);
      setActiveId(id);
    } finally {
      console.log   = origLog;
      console.warn  = origWarn;
      console.error = origError;
      setRunning(false);
    }
  }, [script]);

  const handleKeyDown = useCallback((e: React.KeyboardEvent<HTMLTextAreaElement>) => {
    if ((e.ctrlKey || e.metaKey) && e.key === "Enter") { e.preventDefault(); run(); return; }
    if (e.key === "Tab") {
      e.preventDefault();
      const el = e.currentTarget;
      const s = el.selectionStart, end = el.selectionEnd;
      const next = script.substring(0, s) + "  " + script.substring(end);
      setScript(next);
      requestAnimationFrame(() => { el.selectionStart = el.selectionEnd = s + 2; });
    }
  }, [run, script]);

  const loadFromHistory = (r: RunResult) => {
    setScript(r.script);
    setActiveId(r.id);
  };

  const activeResult = results.find((r) => r.id === activeId) ?? results[results.length - 1] ?? null;

  return (
    <Box sx={{ display: "flex", flex: 1, height: "100%", overflow: "hidden", bgcolor: "#0D1117" }}>

      {/* ── History sidebar ── */}
      {showHistory && (
        <Box sx={{
          width: 240, flexShrink: 0,
          display: "flex", flexDirection: "column",
          borderRight: "1px solid #21262D",
          bgcolor: "#0D1117",
          overflow: "hidden",
        }}>
          <Box sx={{ px: 1.5, py: 1, display: "flex", alignItems: "center", gap: 1, borderBottom: "1px solid #21262D" }}>
            <HistoryIcon sx={{ fontSize: 14, color: "#8B949E" }} />
            <Typography variant="overline" sx={{ color: "#8B949E", flex: 1, fontSize: "0.65rem" }}>
              History
            </Typography>
            {results.length > 0 && (
              <Tooltip title="Clear history">
                <IconButton size="small" onClick={() => { setResults([]); setActiveId(null); }}
                  sx={{ color: "#484F58", p: 0.25, "&:hover": { color: "#8B949E" } }}>
                  <DeleteOutlineIcon sx={{ fontSize: 14 }} />
                </IconButton>
              </Tooltip>
            )}
          </Box>
          <Box sx={{ flex: 1, overflow: "auto", p: 1 }}>
            {results.length === 0 ? (
              <Typography sx={{ fontSize: "0.72rem", color: "#484F58", fontStyle: "italic", px: 0.5, pt: 1 }}>
                No queries yet
              </Typography>
            ) : (
              [...results].reverse().map((r) => (
                <HistoryEntry key={r.id} result={r} active={activeId === r.id} onClick={() => loadFromHistory(r)} />
              ))
            )}
          </Box>
        </Box>
      )}

      {/* ── Main area ── */}
      <Box sx={{ flex: 1, display: "flex", flexDirection: "column", overflow: "hidden", minWidth: 0 }}>

        {/* Editor pane */}
        <Box sx={{ flex: "0 0 42%", display: "flex", flexDirection: "column", borderBottom: "1px solid #21262D" }}>
          {/* Editor toolbar */}
          <Box sx={{
            display: "flex", alignItems: "center", gap: 1,
            px: 2, py: 0.75,
            bgcolor: "#161B22",
            borderBottom: "1px solid #21262D",
          }}>
            <Tooltip title={showHistory ? "Hide history" : "Show history"}>
              <IconButton size="small" onClick={() => setShowHistory((v) => !v)}
                sx={{ color: showHistory ? "#4ADE80" : "#484F58", p: 0.5 }}>
                <HistoryIcon sx={{ fontSize: 16 }} />
              </IconButton>
            </Tooltip>
            <Typography sx={{ fontFamily: MONO, fontSize: "0.72rem", color: "#484F58", flex: 1 }}>
              script.js
            </Typography>
            <Typography sx={{ fontSize: "0.72rem", color: "#484F58" }}>
              Ctrl+Enter
            </Typography>
            <Button
              size="small"
              variant="contained"
              startIcon={running ? <CircularProgress size={12} sx={{ color: "inherit" }} /> : <PlayArrowIcon sx={{ fontSize: 16 }} />}
              onClick={run}
              disabled={running}
              sx={{ py: 0.5, px: 1.5, fontSize: "0.8rem", minWidth: 0 }}
            >
              Run
            </Button>
          </Box>

          {/* Textarea */}
          <Box
            component="textarea"
            value={script}
            onChange={(e: React.ChangeEvent<HTMLTextAreaElement>) => setScript(e.target.value)}
            onKeyDown={handleKeyDown}
            spellCheck={false}
            autoComplete="off"
            sx={{
              flex: 1, resize: "none", border: "none", outline: "none",
              fontFamily: MONO,
              fontSize: "0.8125rem",
              lineHeight: 1.75,
              p: "12px 16px",
              bgcolor: "#0D1117",
              color: "#E6EDF3",
              caretColor: "#4ADE80",
              tabSize: 2,
            }}
          />
        </Box>

        {/* Results pane */}
        <Box sx={{ flex: 1, display: "flex", flexDirection: "column", overflow: "hidden" }}>
          {/* Results toolbar */}
          <Box sx={{
            display: "flex", alignItems: "center", gap: 1.5,
            px: 2, py: 0.75,
            bgcolor: "#161B22",
            borderBottom: "1px solid #21262D",
            flexShrink: 0,
          }}>
            <Typography variant="overline" sx={{ color: "#8B949E", fontSize: "0.65rem", flex: 1 }}>
              Output
            </Typography>
            {activeResult && !activeResult.error && Array.isArray(activeResult.data) && (
              <Chip
                label={`${(activeResult.data as unknown[]).length} docs`}
                size="small"
                sx={{ bgcolor: "rgba(63,185,80,0.12)", color: "#3FB950" }}
              />
            )}
            {activeResult?.error && (
              <Chip label="error" size="small" sx={{ bgcolor: "rgba(248,81,73,0.12)", color: "#F85149" }} />
            )}
            {results.length > 0 && (
              <Tooltip title="Clear output">
                <IconButton size="small" onClick={() => { setResults([]); setActiveId(null); }}
                  sx={{ color: "#484F58", p: 0.5, "&:hover": { color: "#8B949E" } }}>
                  <DeleteOutlineIcon sx={{ fontSize: 14 }} />
                </IconButton>
              </Tooltip>
            )}
          </Box>

          {/* Results scroll area */}
          <Box sx={{ flex: 1, overflow: "auto", p: 2 }}>
            {results.length === 0 ? (
              <Box sx={{ display: "flex", alignItems: "center", justifyContent: "center", height: "100%" }}>
                <Typography sx={{ fontSize: "0.8rem", color: "#484F58", fontStyle: "italic" }}>
                  Run a script to see results
                </Typography>
              </Box>
            ) : (
              <>
                {results.map((r) => <ResultView key={r.id} result={r} />)}
                <div ref={resultsEndRef} />
              </>
            )}
          </Box>
        </Box>
      </Box>
    </Box>
  );
}
