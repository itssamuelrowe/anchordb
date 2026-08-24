import Box from "@mui/material/Box";
import Typography from "@mui/material/Typography";
import CircularProgress from "@mui/material/CircularProgress";
import Alert from "@mui/material/Alert";
import Table from "@mui/material/Table";
import TableBody from "@mui/material/TableBody";
import TableCell from "@mui/material/TableCell";
import TableContainer from "@mui/material/TableContainer";
import TableHead from "@mui/material/TableHead";
import TableRow from "@mui/material/TableRow";
import Paper from "@mui/material/Paper";
import Chip from "@mui/material/Chip";

interface Props {
  loading: boolean;
  error: string | null;
  data: unknown;
  label?: string;
}

function flattenKeys(docs: Record<string, unknown>[]): string[] {
  const keys = new Set<string>();
  for (const doc of docs) Object.keys(doc).forEach((k) => keys.add(k));
  // Put _id first
  const arr = Array.from(keys);
  const idIdx = arr.indexOf("_id");
  if (idIdx > 0) { arr.splice(idIdx, 1); arr.unshift("_id"); }
  return arr;
}

function renderCell(value: unknown): React.ReactNode {
  if (value === null || value === undefined) return <Typography variant="caption" color="text.disabled">null</Typography>;
  if (typeof value === "boolean") return <Chip label={String(value)} size="small" sx={{ fontSize: "0.7rem", height: 20 }} />;
  if (typeof value === "object") return (
    <Typography variant="caption" sx={{ fontFamily: "monospace", color: "text.secondary", fontSize: "0.75rem" }}>
      {JSON.stringify(value)}
    </Typography>
  );
  return <Typography variant="body2">{String(value)}</Typography>;
}

export default function ResultPanel({ loading, error, data, label }: Props) {
  if (loading) {
    return (
      <Box sx={{ display: "flex", alignItems: "center", gap: 1.5, py: 4 }}>
        <CircularProgress size={18} thickness={4} />
        <Typography variant="body2" color="text.secondary">Running…</Typography>
      </Box>
    );
  }

  if (error) {
    return <Alert severity="error" sx={{ borderRadius: 2 }}>{error}</Alert>;
  }

  if (data === null || data === undefined) return null;

  // Array of documents — render as table
  if (Array.isArray(data) && data.length > 0 && typeof data[0] === "object") {
    const docs = data as Record<string, unknown>[];
    const cols = flattenKeys(docs);
    return (
      <Box>
        <Box sx={{ display: "flex", alignItems: "center", gap: 1, mb: 1.5 }}>
          {label && <Typography variant="overline" color="text.secondary">{label}</Typography>}
          <Chip label={`${docs.length} doc${docs.length !== 1 ? "s" : ""}`} size="small"
            sx={{ bgcolor: "secondary.main", color: "primary.main", fontWeight: 600 }} />
        </Box>
        <TableContainer component={Paper} variant="outlined" sx={{ borderRadius: 2, border: "1px solid", borderColor: "divider" }}>
          <Table size="small">
            <TableHead>
              <TableRow>
                {cols.map((c) => <TableCell key={c}>{c}</TableCell>)}
              </TableRow>
            </TableHead>
            <TableBody>
              {docs.map((doc, i) => (
                <TableRow key={i} hover>
                  {cols.map((c) => <TableCell key={c}>{renderCell(doc[c])}</TableCell>)}
                </TableRow>
              ))}
            </TableBody>
          </Table>
        </TableContainer>
      </Box>
    );
  }

  // Empty array
  if (Array.isArray(data) && data.length === 0) {
    return (
      <Box sx={{ py: 3, textAlign: "center" }}>
        <Typography variant="body2" color="text.secondary">No documents matched.</Typography>
      </Box>
    );
  }

  // Single object or primitive — render as JSON
  return (
    <Box>
      {label && <Typography variant="overline" color="text.secondary" sx={{ mb: 1, display: "block" }}>{label}</Typography>}
      <Box sx={{
        bgcolor: "#F9FAFB", border: "1px solid", borderColor: "divider",
        borderRadius: 2, p: 2, fontFamily: "monospace", fontSize: "0.8125rem",
        whiteSpace: "pre-wrap", wordBreak: "break-all", color: "text.primary",
        lineHeight: 1.7,
      }}>
        {JSON.stringify(data, null, 2)}
      </Box>
    </Box>
  );
}
