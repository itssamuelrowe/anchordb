import { useState } from "react";
import Box from "@mui/material/Box";
import Button from "@mui/material/Button";
import TextField from "@mui/material/TextField";
import Typography from "@mui/material/Typography";
import Divider from "@mui/material/Divider";
import Stack from "@mui/material/Stack";
import EditIcon from "@mui/icons-material/EditRounded";
import PageHeader from "../components/PageHeader";
import ResultPanel from "../components/ResultPanel";
import { client } from "../api";

const DEFAULT_SPEC = `{
  "$set": { "status": "active" },
  "$inc": { "score": 10 }
}`;

export default function UpdatePage() {
  const [id, setId]           = useState("user:001");
  const [spec, setSpec]       = useState(DEFAULT_SPEC);
  const [loading, setLoading] = useState(false);
  const [error, setError]     = useState<string | null>(null);
  const [result, setResult]   = useState<unknown>(null);

  const run = async () => {
    setLoading(true); setError(null); setResult(null);
    try {
      const parsed = JSON.parse(spec);
      const res = await client.update(id.trim(), parsed);
      setResult(res.data);
    } catch (e: unknown) {
      setError(e instanceof Error ? e.message : String(e));
    } finally {
      setLoading(false);
    }
  };

  return (
    <Box>
      <PageHeader
        title="Update"
        description="Apply field-level operators to a document. Supports $set, $unset, $inc, $mul, $min, $max, $rename, $currentDate."
      />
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
          <Typography variant="overline" color="text.secondary" sx={{ mb: 0.75, display: "block" }}>
            Update Spec
          </Typography>
          <TextField
            multiline minRows={6} maxRows={16} fullWidth
            value={spec} onChange={(e) => setSpec(e.target.value)}
            slotProps={{ htmlInput: { style: { fontFamily: "monospace", fontSize: "0.8125rem", lineHeight: 1.7 } } }}
          />
        </Box>
        <Box>
          <Button variant="contained" startIcon={<EditIcon />} onClick={run} disabled={loading}>
            Apply Update
          </Button>
        </Box>
      </Stack>
      {(loading || error || result !== null) && (
        <>
          <Divider sx={{ my: 3 }} />
          <ResultPanel loading={loading} error={error} data={result} label="Updated Document" />
        </>
      )}
    </Box>
  );
}
