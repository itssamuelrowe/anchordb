import { useState } from "react";
import Box from "@mui/material/Box";
import Button from "@mui/material/Button";
import TextField from "@mui/material/TextField";
import Typography from "@mui/material/Typography";
import Divider from "@mui/material/Divider";
import Stack from "@mui/material/Stack";
import Tabs from "@mui/material/Tabs";
import Tab from "@mui/material/Tab";
import DeleteIcon from "@mui/icons-material/DeleteOutlineRounded";
import PageHeader from "../components/PageHeader";
import ResultPanel from "../components/ResultPanel";
import { client } from "../api";

export default function DeletePage() {
  const [tab, setTab]         = useState(0);
  const [id, setId]           = useState("user:001");
  const [filter, setFilter]   = useState(`{ "age": { "$lt": 18 } }`);
  const [loading, setLoading] = useState(false);
  const [error, setError]     = useState<string | null>(null);
  const [result, setResult]   = useState<unknown>(null);

  const runOne = async () => {
    setLoading(true); setError(null); setResult(null);
    try {
      const res = await client.deleteOne(id.trim());
      setResult(res.data);
    } catch (e: unknown) {
      setError(e instanceof Error ? e.message : String(e));
    } finally { setLoading(false); }
  };

  const runMany = async () => {
    setLoading(true); setError(null); setResult(null);
    try {
      const f = JSON.parse(filter);
      const res = await client.deleteMany({ filter: f });
      setResult(res.data);
    } catch (e: unknown) {
      setError(e instanceof Error ? e.message : String(e));
    } finally { setLoading(false); }
  };

  return (
    <Box>
      <PageHeader
        title="Delete"
        description="Delete a single document by _id, or delete many documents matching a filter."
      />

      <Tabs value={tab} onChange={(_, v) => { setTab(v); setError(null); setResult(null); }}
        sx={{ mb: 2.5, borderBottom: "1px solid", borderColor: "divider" }}>
        <Tab label="Delete One" />
        <Tab label="Delete Many" />
      </Tabs>

      {tab === 0 && (
        <Stack spacing={2}>
          <Box>
            <Typography variant="overline" color="text.secondary" sx={{ mb: 0.75, display: "block" }}>
              Document ID
            </Typography>
            <TextField
              fullWidth size="small" value={id}
              onChange={(e) => setId(e.target.value)}
              placeholder="user:001"
              slotProps={{ htmlInput: { style: { fontFamily: "monospace", fontSize: "0.875rem" } } }}
            />
          </Box>
          <Box>
            <Button variant="contained" color="error" startIcon={<DeleteIcon />}
              onClick={runOne} disabled={loading}>
              Delete Document
            </Button>
          </Box>
        </Stack>
      )}

      {tab === 1 && (
        <Stack spacing={2}>
          <Box>
            <Typography variant="overline" color="text.secondary" sx={{ mb: 0.75, display: "block" }}>
              Filter
            </Typography>
            <TextField
              multiline minRows={5} maxRows={12} fullWidth
              value={filter} onChange={(e) => setFilter(e.target.value)}
              slotProps={{ htmlInput: { style: { fontFamily: "monospace", fontSize: "0.8125rem", lineHeight: 1.7 } } }}
            />
          </Box>
          <Box>
            <Button variant="contained" color="error" startIcon={<DeleteIcon />}
              onClick={runMany} disabled={loading}>
              Delete Matching
            </Button>
          </Box>
        </Stack>
      )}

      {(loading || error || result !== null) && (
        <>
          <Divider sx={{ my: 3 }} />
          <ResultPanel loading={loading} error={error} data={result} label="Result" />
        </>
      )}
    </Box>
  );
}
