import { useCallback, useEffect, useRef, useState } from "react";
import Box from "@mui/material/Box";
import Button from "@mui/material/Button";
import Typography from "@mui/material/Typography";
import IconButton from "@mui/material/IconButton";
import Tooltip from "@mui/material/Tooltip";
import Chip from "@mui/material/Chip";
import Dialog from "@mui/material/Dialog";
import DialogTitle from "@mui/material/DialogTitle";
import DialogContent from "@mui/material/DialogContent";
import DialogActions from "@mui/material/DialogActions";
import Popover from "@mui/material/Popover";
import CircularProgress from "@mui/material/CircularProgress";
import Collapse from "@mui/material/Collapse";
import AddIcon from "@mui/icons-material/AddRounded";
import SearchIcon from "@mui/icons-material/SearchRounded";
import EditIcon from "@mui/icons-material/EditNoteRounded";
import DeleteIcon from "@mui/icons-material/DeleteOutlineRounded";
import ExpandMoreIcon from "@mui/icons-material/ExpandMoreRounded";
import ExpandLessIcon from "@mui/icons-material/ExpandLessRounded";
import ContentCopyIcon from "@mui/icons-material/ContentCopyRounded";
import RefreshIcon from "@mui/icons-material/RefreshRounded";
import HistoryIcon from "@mui/icons-material/HistoryRounded";
import ChevronLeftIcon from "@mui/icons-material/ChevronLeftRounded";
import ChevronRightIcon from "@mui/icons-material/ChevronRightRounded";
import PlayArrowIcon from "@mui/icons-material/PlayArrowRounded";
import { client, type Doc, type HistoryEntry } from "../api";
import JsonTree from "../components/JsonTree";

const MONO = '"JetBrains Mono","Fira Code",ui-monospace,monospace';

const TEXTAREA_STYLE: React.CSSProperties = {
  width: "100%",
  minHeight: 160,
  resize: "vertical",
  border: "none",
  outline: "none",
  fontFamily: '"JetBrains Mono","Fira Code",ui-monospace,monospace',
  fontSize: "0.8125rem",
  lineHeight: 1.75,
  padding: "10px 14px",
  backgroundColor: "#0D1117",
  color: "#E6EDF3",
  caretColor: "#4ADE80",
  boxSizing: "border-box",
};

// ---------------------------------------------------------------------------
// Filter popover — anchored directly to the filter pill
// ---------------------------------------------------------------------------

interface FilterPopoverProps {
  anchorEl: HTMLElement | null;
  open: boolean;
  initial: string;
  onClose: () => void;
  onApply: (json: string) => void;
}

function FilterPopover({ anchorEl, open, initial, onClose, onApply }: FilterPopoverProps) {
  const [text, setText] = useState(initial);
  const taRef = useRef<HTMLTextAreaElement>(null);
  const savedPos = useRef<{ start: number; end: number } | null>(null);

  useEffect(() => {
    if (open) {
      setText(initial);
      setTimeout(() => {
        const el = taRef.current;
        if (!el) return;
        el.focus();
        const pos = savedPos.current;
        if (pos) {
          el.selectionStart = Math.min(pos.start, initial.length);
          el.selectionEnd   = Math.min(pos.end,   initial.length);
        } else {
          el.selectionStart = el.selectionEnd = initial.length;
        }
      }, 60);
    }
  }, [open, initial]);

  const savePos = () => {
    const el = taRef.current;
    if (el) savedPos.current = { start: el.selectionStart, end: el.selectionEnd };
  };

  const apply = () => { savedPos.current = null; onApply(text); onClose(); };

  const handleClose = () => {
    const el = taRef.current;
    if (el) savedPos.current = { start: el.selectionStart, end: el.selectionEnd };
    onClose();
  };

  const handleKeyDown = (e: React.KeyboardEvent<HTMLTextAreaElement>) => {
    if ((e.ctrlKey || e.metaKey) && e.key === "Enter") { e.preventDefault(); apply(); return; }
    if (e.key === "Escape") { onClose(); return; }
    if (e.key === "Tab") {
      e.preventDefault();
      const el = e.currentTarget;
      const s = el.selectionStart, end = el.selectionEnd;
      const next = text.substring(0, s) + "  " + text.substring(end);
      setText(next);
      requestAnimationFrame(() => { el.selectionStart = el.selectionEnd = s + 2; });
    }
  };

  return (
    <Popover
      open={open}
      anchorEl={anchorEl}
      onClose={handleClose}
      anchorOrigin={{ vertical: "top", horizontal: "left" }}
      transformOrigin={{ vertical: "top", horizontal: "left" }}
      slotProps={{
        paper: {
          sx: {
            bgcolor: "#0D1117",
            border: "1px solid #388BFD",
            borderRadius: 1,
            overflow: "hidden",
            boxShadow: "0 8px 24px rgba(0,0,0,0.5)",
          },
        },
      }}
      disableAutoFocus
    >
      <Box sx={{ width: anchorEl ? Math.max(anchorEl.getBoundingClientRect().width, 520) : 520 }}>
        <textarea
          ref={taRef}
          value={text}
          onChange={e => setText(e.target.value)}
          onKeyDown={handleKeyDown}
          onKeyUp={savePos}
          onMouseUp={savePos}
          spellCheck={false}
          style={TEXTAREA_STYLE}
        />
        <Box sx={{
          display: "flex", alignItems: "center", justifyContent: "space-between",
          px: 1.5, py: 0.75, borderTop: "1px solid #21262D", bgcolor: "#161B22",
        }}>
          <Typography sx={{ fontFamily: MONO, fontSize: "0.65rem", color: "#484F58" }}>
            Ctrl+Enter to apply · Esc to dismiss
          </Typography>
          <Button size="small" variant="contained" onClick={apply}
            sx={{ py: 0.4, px: 1.25, fontSize: "0.75rem", minWidth: 0 }}>
            Apply
          </Button>
        </Box>
      </Box>
    </Popover>
  );
}

// ---------------------------------------------------------------------------
// JSON editor dialog — shared for Insert and Edit
// ---------------------------------------------------------------------------

interface JsonDialogProps {
  open:    boolean;
  title:   string;
  initial: string;
  onClose: () => void;
  onSave:  (json: string) => Promise<void> | void;
  saveLabel?: string;
}

function JsonDialog({ open, title, initial, onClose, onSave, saveLabel = "Save" }: JsonDialogProps) {
  const [text,   setText]   = useState(initial);
  const [saving, setSaving] = useState(false);
  const [err,    setErr]    = useState<string | null>(null);
  const taRef = useRef<HTMLTextAreaElement>(null);

  useEffect(() => {
    if (open) { setText(initial); setErr(null); }
  }, [open, initial]);

  useEffect(() => {
    if (open) setTimeout(() => taRef.current?.focus(), 80);
  }, [open]);

  const handleSave = async () => {
    setErr(null);
    let parsed: unknown;
    try { parsed = JSON.parse(text); } catch { setErr("Invalid JSON"); return; }
    if (typeof parsed !== "object" || parsed === null || Array.isArray(parsed)) {
      setErr("Must be a JSON object { … }"); return;
    }
    setSaving(true);
    try { await onSave(text); onClose(); }
    catch (e: unknown) { setErr(e instanceof Error ? e.message : String(e)); }
    finally { setSaving(false); }
  };

  const handleKeyDown = (e: React.KeyboardEvent<HTMLTextAreaElement>) => {
    if ((e.ctrlKey || e.metaKey) && e.key === "Enter") { e.preventDefault(); handleSave(); return; }
    if (e.key === "Escape") { onClose(); return; }
    if (e.key === "Tab") {
      e.preventDefault();
      const el = e.currentTarget;
      const s = el.selectionStart, end = el.selectionEnd;
      const next = text.substring(0, s) + "  " + text.substring(end);
      setText(next);
      requestAnimationFrame(() => { el.selectionStart = el.selectionEnd = s + 2; });
    }
  };

  return (
    <Dialog open={open} onClose={onClose}
      slotProps={{ paper: { sx: { bgcolor: "#161B22", border: "1px solid #21262D", borderRadius: 2, width: 600, maxWidth: "96vw" } } }}>
      <DialogTitle sx={{ fontSize: "0.9375rem", fontWeight: 700, color: "#E6EDF3", pb: 1, borderBottom: "1px solid #21262D" }}>
        {title}
      </DialogTitle>
      <DialogContent sx={{ p: 0 }}>
        <Box sx={{ bgcolor: "#0D1117", mx: 2, mt: 2, borderRadius: 1, border: "1px solid #21262D", overflow: "hidden" }}>
          <Box sx={{ px: 2, py: 0.6, bgcolor: "#161B22", borderBottom: "1px solid #21262D" }}>
            <Typography sx={{ fontFamily: MONO, fontSize: "0.68rem", color: "#484F58" }}>
              JSON · Tab to indent · Ctrl+Enter to save
            </Typography>
          </Box>
          <textarea
            ref={taRef}
            value={text}
            onChange={e => setText(e.target.value)}
            onKeyDown={handleKeyDown}
            spellCheck={false}
            style={{ ...TEXTAREA_STYLE, minHeight: 200 }}
          />
        </Box>
        {err && (
          <Box sx={{ mx: 2, mt: 1, px: 1.5, py: 0.75, bgcolor: "rgba(248,81,73,0.08)", border: "1px solid rgba(248,81,73,0.2)", borderRadius: 1 }}>
            <Typography sx={{ fontFamily: MONO, fontSize: "0.78rem", color: "#F85149" }}>{err}</Typography>
          </Box>
        )}
        <Box sx={{ height: 16 }} />
      </DialogContent>
      <DialogActions sx={{ px: 2, py: 1.5, borderTop: "1px solid #21262D", gap: 1 }}>
        <Button onClick={onClose} variant="outlined" size="small"
          sx={{ color: "#8B949E", borderColor: "#30363D", "&:hover": { borderColor: "#484F58" } }}>
          Cancel
        </Button>
        <Button onClick={handleSave} variant="contained" size="small" disabled={saving}
          startIcon={saving ? <CircularProgress size={12} sx={{ color: "inherit" }} /> : undefined}>
          {saveLabel}
        </Button>
      </DialogActions>
    </Dialog>
  );
}

// ---------------------------------------------------------------------------
// Confirm delete dialog
// ---------------------------------------------------------------------------

function ConfirmDelete({ id, onClose, onConfirm }: { id: string | null; onClose: () => void; onConfirm: () => Promise<void> }) {
  const [deleting, setDeleting] = useState(false);
  const handle = async () => {
    setDeleting(true);
    try { await onConfirm(); onClose(); } finally { setDeleting(false); }
  };
  return (
    <Dialog open={!!id} onClose={onClose}
      slotProps={{ paper: { sx: { bgcolor: "#161B22", border: "1px solid #21262D", borderRadius: 2, width: 400 } } }}>
      <DialogTitle sx={{ fontSize: "0.9375rem", fontWeight: 700, color: "#E6EDF3", pb: 1 }}>
        Delete document?
      </DialogTitle>
      <DialogContent>
        <Typography sx={{ fontSize: "0.875rem", color: "#8B949E" }}>
          Permanently delete{" "}
          <Typography component="span" sx={{ fontFamily: MONO, fontSize: "0.8rem", color: "#E6EDF3" }}>{id}</Typography>
          . This cannot be undone.
        </Typography>
      </DialogContent>
      <DialogActions sx={{ px: 2, py: 1.5, borderTop: "1px solid #21262D", gap: 1 }}>
        <Button onClick={onClose} variant="outlined" size="small" sx={{ color: "#8B949E", borderColor: "#30363D" }}>Cancel</Button>
        <Button onClick={handle} variant="contained" size="small" disabled={deleting}
          sx={{ bgcolor: "#F85149", "&:hover": { bgcolor: "#DA3633" } }}
          startIcon={deleting ? <CircularProgress size={12} sx={{ color: "inherit" }} /> : <DeleteIcon sx={{ fontSize: 14 }} />}>
          Delete
        </Button>
      </DialogActions>
    </Dialog>
  );
}

// ---------------------------------------------------------------------------
// Document card
// ---------------------------------------------------------------------------

function DocCard({ doc, onEdit, onDelete }: { doc: Doc; onEdit: (d: Doc) => void; onDelete: (id: string) => void }) {
  const [expanded, setExpanded] = useState(false);
  const previewFields = Object.entries(doc).filter(([k]) => k !== "_id").slice(0, 3);
  const extraCount = Object.keys(doc).length - 1 - previewFields.length;

  return (
    <Box sx={{ border: "1px solid #21262D", borderRadius: 1, overflow: "hidden", mb: 1,
      "&:hover": { borderColor: "#30363D" }, transition: "border-color 0.15s" }}>
      <Box sx={{ display: "flex", alignItems: "center", gap: 1, px: 2, py: 1,
        bgcolor: "#161B22", cursor: "pointer", userSelect: "none" }}
        onClick={() => setExpanded(v => !v)}>
        {/* _id always visible before expansion */}
        <Typography sx={{ fontFamily: MONO, fontSize: "0.75rem", flexShrink: 0 }}>
          <span style={{ color: "#484F58" }}>_id: </span>
          <span style={{ color: "#58A6FF" }}>{doc._id}</span>
        </Typography>
        <Box sx={{ flex: 1, display: "flex", gap: 1.5, overflow: "hidden", ml: 1.5 }}>
          {previewFields.map(([k, v]) => (
            <Typography key={k} sx={{ fontFamily: MONO, fontSize: "0.72rem", color: "#8B949E", whiteSpace: "nowrap" }}>
              <span style={{ color: "#79C0FF" }}>{k}</span>
              <span style={{ color: "#484F58" }}>: </span>
              <span style={{ color: typeof v === "string" ? "#A5D6FF" : typeof v === "number" ? "#F2CC60" : "#E6EDF3" }}>
                {typeof v === "string" ? `"${v}"` : String(v)}
              </span>
            </Typography>
          ))}
          {extraCount > 0 && (
            <Typography sx={{ fontFamily: MONO, fontSize: "0.72rem", color: "#484F58" }}>
              +{extraCount} more
            </Typography>
          )}
        </Box>
        <Box sx={{ display: "flex", gap: 0.25, flexShrink: 0 }} onClick={e => e.stopPropagation()}>
          <Tooltip title="Copy">
            <IconButton size="small" onClick={() => navigator.clipboard.writeText(JSON.stringify(doc, null, 2))}
              sx={{ color: "#484F58", p: 0.5, "&:hover": { color: "#8B949E" } }}>
              <ContentCopyIcon sx={{ fontSize: 14 }} />
            </IconButton>
          </Tooltip>
          <Tooltip title="Edit">
            <IconButton size="small" onClick={() => onEdit(doc)}
              sx={{ color: "#484F58", p: 0.5, "&:hover": { color: "#58A6FF" } }}>
              <EditIcon sx={{ fontSize: 15 }} />
            </IconButton>
          </Tooltip>
          <Tooltip title="Delete">
            <IconButton size="small" onClick={() => onDelete(doc._id)}
              sx={{ color: "#484F58", p: 0.5, "&:hover": { color: "#F85149" } }}>
              <DeleteIcon sx={{ fontSize: 15 }} />
            </IconButton>
          </Tooltip>
        </Box>
        <Box sx={{ color: "#484F58", display: "flex", ml: 0.5 }}>
          {expanded ? <ExpandLessIcon sx={{ fontSize: 16 }} /> : <ExpandMoreIcon sx={{ fontSize: 16 }} />}
        </Box>
      </Box>
      <Collapse in={expanded}>
        <Box sx={{ bgcolor: "#0D1117", borderTop: "1px solid #21262D" }}>
          <JsonTree data={doc} />
        </Box>
      </Collapse>
    </Box>
  );
}

// ---------------------------------------------------------------------------
// History detail dialog
// ---------------------------------------------------------------------------

function HistoryDetailDialog({ entry, onClose, onRerun }: {
  entry: HistoryEntry | null;
  onClose: () => void;
  onRerun: (entry: HistoryEntry) => void;
}) {
  if (!entry) return null;
  const ts = entry._id.replace("qlog:", "").slice(0, -6);
  const date = new Date(Number(ts) / 1_000_000);
  const timeStr = date.toLocaleTimeString("en-GB", { hour12: false });
  const hasFilter = !!entry.body?.filter;

  return (
    <Dialog open={!!entry} onClose={onClose}
      slotProps={{ paper: { sx: { bgcolor: "#161B22", border: "1px solid #21262D", borderRadius: 2, width: 520, maxWidth: "96vw" } } }}>
      <DialogTitle sx={{ fontSize: "0.9375rem", fontWeight: 700, color: "#E6EDF3", pb: 1, borderBottom: "1px solid #21262D",
        display: "flex", alignItems: "center", gap: 1 }}>
        <Typography component="span" sx={{ fontFamily: MONO, fontSize: "0.78rem", fontWeight: 700,
          color: METHOD_COLOR[entry.method] ?? "#8B949E" }}>
          {entry.method}
        </Typography>
        <Typography component="span" sx={{ fontFamily: MONO, fontSize: "0.78rem", color: "#8B949E", flex: 1 }}>
          {entry.path}
        </Typography>
        <Typography component="span" sx={{ fontFamily: MONO, fontSize: "0.75rem",
          color: entry.status < 400 ? "#3FB950" : "#F85149" }}>
          {entry.status}
        </Typography>
      </DialogTitle>
      <DialogContent sx={{ pt: 2 }}>
        <Box sx={{ display: "flex", gap: 2, mb: 2 }}>
          <Typography sx={{ fontSize: "0.78rem", color: "#484F58" }}>
            Time: <span style={{ color: "#8B949E" }}>{timeStr}</span>
          </Typography>
          <Typography sx={{ fontSize: "0.78rem", color: "#484F58" }}>
            Duration: <span style={{ color: "#8B949E" }}>{entry.ms}ms</span>
          </Typography>
        </Box>
        {entry.body && Object.keys(entry.body).length > 0 && (
          <Box sx={{ bgcolor: "#0D1117", border: "1px solid #21262D", borderRadius: 1, overflow: "hidden" }}>
            <Box sx={{ px: 2, py: 0.5, bgcolor: "#161B22", borderBottom: "1px solid #21262D" }}>
              <Typography sx={{ fontFamily: MONO, fontSize: "0.65rem", color: "#484F58" }}>body</Typography>
            </Box>
            <Box sx={{ p: 1.5 }}>
              <JsonTree data={entry.body} />
            </Box>
          </Box>
        )}
      </DialogContent>
      <DialogActions sx={{ px: 2, py: 1.5, borderTop: "1px solid #21262D", gap: 1 }}>
        <Button onClick={onClose} variant="outlined" size="small"
          sx={{ color: "#8B949E", borderColor: "#30363D", "&:hover": { borderColor: "#484F58" } }}>
          Close
        </Button>
        {hasFilter && (
          <Button onClick={() => { onRerun(entry); onClose(); }} variant="contained" size="small"
            startIcon={<PlayArrowIcon sx={{ fontSize: 14 }} />}>
            Rerun
          </Button>
        )}
      </DialogActions>
    </Dialog>
  );
}

// ---------------------------------------------------------------------------
// History sidebar entry
// ---------------------------------------------------------------------------

const METHOD_COLOR: Record<string, string> = {
  POST: "#58A6FF", PATCH: "#D29922", DELETE: "#F85149", GET: "#3FB950",
};

function HistorySidebarEntry({ entry, onClick }: { entry: HistoryEntry; onClick: () => void }) {
  const ts = entry._id.replace("qlog:", "").slice(0, -6);
  const date = new Date(Number(ts) / 1_000_000);
  const timeStr = date.toLocaleTimeString("en-GB", { hour12: false });
  const filterText = entry.body?.filter ? JSON.stringify(entry.body.filter) : "";

  return (
    <Box onClick={onClick} sx={{
      px: 1.5, py: 0.875, cursor: "pointer", borderRadius: 1, mb: 0.5,
      "&:hover": { bgcolor: "rgba(255,255,255,0.04)" },
    }}>
      <Box sx={{ display: "flex", alignItems: "center", gap: 0.75, mb: 0.25 }}>
        <Typography sx={{ fontFamily: MONO, fontSize: "0.68rem", fontWeight: 700,
          color: METHOD_COLOR[entry.method] ?? "#8B949E", flexShrink: 0 }}>
          {entry.method}
        </Typography>
        <Typography sx={{ fontFamily: MONO, fontSize: "0.68rem", color: "#484F58", flex: 1,
          overflow: "hidden", textOverflow: "ellipsis", whiteSpace: "nowrap" }}>
          {entry.path}
        </Typography>
        <Typography sx={{ fontFamily: MONO, fontSize: "0.65rem", color: entry.status < 400 ? "#3FB950" : "#F85149" }}>
          {entry.status}
        </Typography>
      </Box>
      <Box sx={{ display: "flex", alignItems: "center", gap: 1 }}>
        <Typography sx={{ fontFamily: MONO, fontSize: "0.65rem", color: "#484F58" }}>{timeStr}</Typography>
        {filterText && (
          <Typography sx={{ fontFamily: MONO, fontSize: "0.65rem", color: "#8B949E",
            overflow: "hidden", textOverflow: "ellipsis", whiteSpace: "nowrap", flex: 1 }}>
            {filterText}
          </Typography>
        )}
      </Box>
    </Box>
  );
}

// ---------------------------------------------------------------------------
// Main BrowserPage
// ---------------------------------------------------------------------------

export default function BrowserPage() {
  const [filter,      setFilter]      = useState("{}");
  const [docs,        setDocs]        = useState<Doc[] | null>(null);
  const [loading,     setLoading]     = useState(false);
  const [error,       setError]       = useState<string | null>(null);
  const [insertOpen,  setInsertOpen]  = useState(false);
  const [editDoc,     setEditDoc]     = useState<Doc | null>(null);
  const [deleteId,    setDeleteId]    = useState<string | null>(null);
  const [filterOpen,  setFilterOpen]  = useState(false);
  const [history,     setHistory]     = useState<HistoryEntry[]>([]);
  const [showHistory, setShowHistory] = useState(true);
  const [historyEntry, setHistoryEntry] = useState<HistoryEntry | null>(null);
  const historyTimer   = useRef<ReturnType<typeof setTimeout> | null>(null);
  const filterAnchorRef = useRef<HTMLDivElement>(null);

  const refreshHistory = useCallback(() => {
    client.queryHistory(100)
      .then(r => setHistory(r.data))
      .catch(() => {});
  }, []);

  useEffect(() => { refreshHistory(); }, [refreshHistory]);

  const runQuery = useCallback(async (filterText = filter, silent = false) => {
    setLoading(true); setError(null);
    try {
      const parsed = JSON.parse(filterText);
      const res = await client.query({ filter: parsed }, silent);
      setDocs(res.data);
    } catch (e: unknown) {
      setError(e instanceof Error ? e.message : String(e));
      setDocs(null);
    } finally {
      setLoading(false);
      if (!silent) {
        if (historyTimer.current) clearTimeout(historyTimer.current);
        historyTimer.current = setTimeout(refreshHistory, 300);
      }
    }
  }, [filter, refreshHistory]);

  const handleFilterApply = (json: string) => {
    setFilter(json);
    runQuery(json);
  };

  const handleInsert = async (json: string) => {
    await client.insert(JSON.parse(json) as Doc);
    await runQuery();
  };

  const handleEdit = async (json: string) => {
    if (!editDoc) return;
    const { _id, ...rest } = JSON.parse(json) as Doc;
    void _id;
    await client.update(editDoc._id, { $set: rest });
    await runQuery();
  };

  const handleDelete = async () => {
    if (!deleteId) return;
    await client.deleteOne(deleteId);
    setDocs(prev => prev?.filter(d => d._id !== deleteId) ?? null);
    setTimeout(refreshHistory, 300);
  };

  const handleRerun = (entry: HistoryEntry) => {
    if (entry.body?.filter) {
      const f = JSON.stringify(entry.body.filter, null, 2);
      setFilter(f);
      runQuery(f);
    }
  };

  const handleHistoryClick = (entry: HistoryEntry) => {
    setHistoryEntry(entry);
  };

  return (
    <Box sx={{ display: "flex", flex: 1, height: "100%", overflow: "hidden", bgcolor: "#0D1117" }}>

      {/* History sidebar */}
      {showHistory && (
        <Box sx={{ width: 260, flexShrink: 0, display: "flex", flexDirection: "column",
          borderRight: "1px solid #21262D", bgcolor: "#0D1117", overflow: "hidden" }}>
          <Box sx={{ px: 1.5, py: 0.875, display: "flex", alignItems: "center", gap: 1,
            borderBottom: "1px solid #21262D", bgcolor: "#161B22" }}>
            <HistoryIcon sx={{ fontSize: 13, color: "#8B949E" }} />
            <Typography sx={{ fontSize: "0.68rem", fontWeight: 600, color: "#8B949E",
              textTransform: "uppercase", letterSpacing: "0.07em", flex: 1 }}>
              History
            </Typography>
            <Tooltip title="Refresh history">
              <IconButton size="small" onClick={refreshHistory}
                sx={{ color: "#484F58", p: 0.25, "&:hover": { color: "#8B949E" } }}>
                <RefreshIcon sx={{ fontSize: 13 }} />
              </IconButton>
            </Tooltip>
            <Tooltip title="Hide history">
              <IconButton size="small" onClick={() => setShowHistory(false)}
                sx={{ color: "#484F58", p: 0.25, "&:hover": { color: "#8B949E" } }}>
                <ChevronLeftIcon sx={{ fontSize: 15 }} />
              </IconButton>
            </Tooltip>
          </Box>
          <Box sx={{ flex: 1, overflow: "auto", p: 0.75 }}>
            {history.length === 0 ? (
              <Typography sx={{ fontSize: "0.72rem", color: "#484F58", fontStyle: "italic", px: 0.75, pt: 1 }}>
                No history yet
              </Typography>
            ) : (
              history.map(e => (
                <HistorySidebarEntry key={e._id} entry={e} onClick={() => handleHistoryClick(e)} />
              ))
            )}
          </Box>
        </Box>
      )}

      {/* Main area */}
      <Box sx={{ flex: 1, display: "flex", flexDirection: "column", overflow: "hidden", minWidth: 0 }}>

        {/* Toolbar */}
        <Box sx={{ display: "flex", alignItems: "center", gap: 1.5, px: 2, py: 1,
          bgcolor: "#161B22", borderBottom: "1px solid #21262D", flexShrink: 0, minHeight: 48 }}>

          {!showHistory && (
            <Tooltip title="Show history">
              <IconButton size="small" onClick={() => setShowHistory(true)}
                sx={{ color: "#484F58", p: 0.5, "&:hover": { color: "#8B949E" } }}>
                <ChevronRightIcon sx={{ fontSize: 16 }} />
              </IconButton>
            </Tooltip>
          )}

          {/* Filter pill — click to open popover anchored to this element */}
          <Box ref={filterAnchorRef} onClick={() => setFilterOpen(true)} sx={{
            display: "flex", alignItems: "center", flex: 1, minWidth: 240,
            bgcolor: "#0D1117", border: "1px solid",
            borderColor: filterOpen ? "#388BFD" : "#21262D",
            borderRadius: 1,
            px: 1.5, gap: 1, cursor: "text",
            "&:hover": { borderColor: "#388BFD" },
            transition: "border-color 0.15s",
          }}>
            <SearchIcon sx={{ fontSize: 14, color: "#484F58", flexShrink: 0 }} />
            <Typography sx={{
              fontFamily: MONO, fontSize: "0.78rem",
              color: filter === "{}" ? "#484F58" : "#E6EDF3",
              py: 0.75, flex: 1, overflow: "hidden", textOverflow: "ellipsis", whiteSpace: "nowrap",
            }}>
              {filter === "{}" ? 'Filter: { "field": "value" }' : filter}
            </Typography>
          </Box>

          <Tooltip title="Refresh results">
            <span>
              <IconButton size="small" onClick={() => runQuery()} disabled={loading || docs === null}
                sx={{ color: "#8B949E", "&:hover": { color: "#E6EDF3" }, "&.Mui-disabled": { color: "#30363D" } }}>
                <RefreshIcon sx={{ fontSize: 16 }} />
              </IconButton>
            </span>
          </Tooltip>

          <Button variant="outlined" size="small"
            startIcon={<AddIcon sx={{ fontSize: 15 }} />}
            onClick={() => setInsertOpen(true)}
            sx={{ py: 0.6, px: 1.5, fontSize: "0.8rem", whiteSpace: "nowrap",
              borderColor: "#30363D", color: "#E6EDF3",
              "&:hover": { borderColor: "#4ADE80", color: "#4ADE80", bgcolor: "rgba(74,222,128,0.06)" } }}>
            Insert Document
          </Button>
        </Box>

        {/* Results */}
        <Box sx={{ flex: 1, overflow: "auto", p: 2 }}>
          {error && (
            <Box sx={{ mb: 2, px: 2, py: 1.25, bgcolor: "rgba(248,81,73,0.08)",
              border: "1px solid rgba(248,81,73,0.2)", borderRadius: 1 }}>
              <Typography sx={{ fontFamily: MONO, fontSize: "0.8rem", color: "#F85149" }}>{error}</Typography>
            </Box>
          )}

          {docs === null && !loading && !error && (
            <Box sx={{ display: "flex", flexDirection: "column", alignItems: "center",
              justifyContent: "center", height: "60%", gap: 1.5 }}>
              <SearchIcon sx={{ fontSize: 36, color: "#21262D" }} />
              <Typography sx={{ fontSize: "0.875rem", color: "#484F58" }}>
                Click the filter bar or press <strong style={{ color: "#8B949E" }}>Find</strong> to query documents
              </Typography>
              <Typography sx={{ fontFamily: MONO, fontSize: "0.75rem", color: "#30363D" }}>
                {"{ }"} returns all documents
              </Typography>
            </Box>
          )}

          {loading && (
            <Box sx={{ display: "flex", alignItems: "center", gap: 1.5, py: 3 }}>
              <CircularProgress size={16} sx={{ color: "#4ADE80" }} />
              <Typography sx={{ fontSize: "0.8rem", color: "#8B949E" }}>Querying…</Typography>
            </Box>
          )}

          {!loading && docs !== null && (
            <>
              <Box sx={{ display: "flex", alignItems: "center", gap: 1.5, mb: 1.5 }}>
                <Chip label={`${docs.length} document${docs.length !== 1 ? "s" : ""}`} size="small"
                  sx={{ bgcolor: "rgba(63,185,80,0.12)", color: "#3FB950", fontFamily: MONO }} />
                {docs.length === 0 && (
                  <Typography sx={{ fontSize: "0.78rem", color: "#484F58" }}>No documents matched.</Typography>
                )}
              </Box>
              {docs.map(doc => (
                <DocCard key={doc._id} doc={doc}
                  onEdit={d => setEditDoc(d)}
                  onDelete={id => setDeleteId(id)} />
              ))}
            </>
          )}
        </Box>
      </Box>

      {/* History detail dialog */}
      <HistoryDetailDialog
        entry={historyEntry}
        onClose={() => setHistoryEntry(null)}
        onRerun={handleRerun}
      />

      {/* Filter popover — anchored to the filter pill */}
      <FilterPopover
        anchorEl={filterAnchorRef.current}
        open={filterOpen}
        initial={filter}
        onClose={() => setFilterOpen(false)}
        onApply={handleFilterApply}
      />

      {/* Insert dialog */}
      <JsonDialog
        key={insertOpen ? "insert-open" : "insert-closed"}
        open={insertOpen}
        title="Insert Document"
        initial={"{\n  \"_id\": \"\"\n}"}
        onClose={() => setInsertOpen(false)}
        onSave={handleInsert}
      />

      {/* Edit dialog */}
      <JsonDialog
        key={editDoc?._id ?? "edit-closed"}
        open={!!editDoc}
        title={`Edit — ${editDoc?._id ?? ""}`}
        initial={editDoc ? JSON.stringify(editDoc, null, 2) : "{}"}
        onClose={() => setEditDoc(null)}
        onSave={handleEdit}
      />

      {/* Delete confirm */}
      <ConfirmDelete
        id={deleteId}
        onClose={() => setDeleteId(null)}
        onConfirm={handleDelete}
      />
    </Box>
  );
}
