import { useCallback, useEffect, useState } from "react";
import Box from "@mui/material/Box";
import Typography from "@mui/material/Typography";
import Table from "@mui/material/Table";
import TableBody from "@mui/material/TableBody";
import TableCell from "@mui/material/TableCell";
import TableContainer from "@mui/material/TableContainer";
import TableHead from "@mui/material/TableHead";
import TableRow from "@mui/material/TableRow";
import IconButton from "@mui/material/IconButton";
import Tooltip from "@mui/material/Tooltip";
import CircularProgress from "@mui/material/CircularProgress";
import RefreshIcon from "@mui/icons-material/RefreshRounded";
import StorageIcon from "@mui/icons-material/StorageRounded";
import ArticleIcon from "@mui/icons-material/ArticleRounded";
import HistoryIcon from "@mui/icons-material/HistoryRounded";
import LayersIcon from "@mui/icons-material/LayersRounded";
import FolderIcon from "@mui/icons-material/FolderOpenRounded";
import { client, type StatsResponse } from "../api";

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

function fmtBytes(n: number): string {
  if (n === 0) return "0 B";
  const units = ["B", "KB", "MB", "GB"];
  const i = Math.floor(Math.log(n) / Math.log(1024));
  return `${(n / Math.pow(1024, i)).toFixed(i === 0 ? 0 : 1)} ${units[i]}`;
}

function fmtDate(unixSec: number): string {
  if (!unixSec) return "—";
  return new Date(unixSec * 1000).toLocaleString("en-GB", {
    day: "2-digit", month: "short", year: "numeric",
    hour: "2-digit", minute: "2-digit",
  });
}

// ---------------------------------------------------------------------------
// Stat card
// ---------------------------------------------------------------------------

interface CardProps {
  icon: React.ReactNode;
  label: string;
  value: string;
  sub?: string;
  accent?: string;
}

function StatCard({ icon, label, value, sub, accent = "#4ADE80" }: CardProps) {
  return (
    <Box sx={{
      bgcolor: "#161B22",
      border: "1px solid #21262D",
      borderRadius: 1.5,
      p: 2.5,
      display: "flex",
      flexDirection: "column",
      gap: 1,
      minWidth: 0,
    }}>
      <Box sx={{ display: "flex", alignItems: "center", gap: 1 }}>
        <Box sx={{ color: accent, display: "flex", alignItems: "center" }}>{icon}</Box>
        <Typography sx={{ fontSize: "0.72rem", fontWeight: 600, color: "#8B949E", textTransform: "uppercase", letterSpacing: "0.07em" }}>
          {label}
        </Typography>
      </Box>
      <Typography sx={{ fontSize: "1.5rem", fontWeight: 700, color: "#E6EDF3", lineHeight: 1 }}>
        {value}
      </Typography>
      {sub && (
        <Typography sx={{ fontSize: "0.75rem", color: "#8B949E" }}>
          {sub}
        </Typography>
      )}
    </Box>
  );
}

// ---------------------------------------------------------------------------
// Section header
// ---------------------------------------------------------------------------

function SectionLabel({ children }: { children: React.ReactNode }) {
  return (
    <Typography sx={{
      fontSize: "0.72rem", fontWeight: 600, color: "#8B949E",
      textTransform: "uppercase", letterSpacing: "0.07em",
      mb: 1.5,
    }}>
      {children}
    </Typography>
  );
}

// ---------------------------------------------------------------------------
// Main component
// ---------------------------------------------------------------------------

export default function StatsPage() {
  const [stats,   setStats]   = useState<StatsResponse | null>(null);
  const [loading, setLoading] = useState(false);
  const [error,   setError]   = useState<string | null>(null);
  const [lastFetched, setLastFetched] = useState<Date | null>(null);

  const fetch = useCallback(async () => {
    setLoading(true);
    setError(null);
    try {
      const res = await client.stats();
      setStats(res.data);
      setLastFetched(new Date());
    } catch (e: unknown) {
      setError(e instanceof Error ? e.message : String(e));
    } finally {
      setLoading(false);
    }
  }, []);

  useEffect(() => { fetch(); }, [fetch]);

  return (
    <Box sx={{ flex: 1, overflow: "auto", p: 3, bgcolor: "#0D1117" }}>
      {/* Page header */}
      <Box sx={{ display: "flex", alignItems: "center", gap: 1.5, mb: 3 }}>
        <Typography sx={{ fontSize: "1rem", fontWeight: 700, color: "#E6EDF3", flex: 1 }}>
          Database Stats
        </Typography>
        {lastFetched && (
          <Typography sx={{ fontSize: "0.72rem", color: "#484F58" }}>
            Updated {lastFetched.toLocaleTimeString("en-GB", { hour12: false })}
          </Typography>
        )}
        <Tooltip title="Refresh">
          <IconButton size="small" onClick={fetch} disabled={loading}
            sx={{ color: "#8B949E", "&:hover": { color: "#E6EDF3" } }}>
            {loading
              ? <CircularProgress size={14} sx={{ color: "inherit" }} />
              : <RefreshIcon sx={{ fontSize: 16 }} />}
          </IconButton>
        </Tooltip>
      </Box>

      {error && (
        <Box sx={{ mb: 3, px: 2, py: 1.5, bgcolor: "rgba(248,81,73,0.08)", border: "1px solid rgba(248,81,73,0.25)", borderRadius: 1 }}>
          <Typography sx={{ fontSize: "0.8rem", color: "#F85149", fontFamily: "monospace" }}>{error}</Typography>
        </Box>
      )}

      {stats && (
        <>
          {/* Summary cards */}
          <Box sx={{ display: "grid", gridTemplateColumns: "repeat(auto-fill, minmax(200px, 1fr))", gap: 2, mb: 4 }}>
            <StatCard
              icon={<StorageIcon sx={{ fontSize: 18 }} />}
              label="Total size"
              value={fmtBytes(stats.totalBytes)}
              sub={`WAL ${fmtBytes(stats.walBytes)} · SST ${fmtBytes(stats.sstBytes)}`}
            />
            <StatCard
              icon={<LayersIcon sx={{ fontSize: 18 }} />}
              label="SST segments"
              value={String(stats.segmentCount)}
              sub={stats.segmentCount === 1 ? "1 segment on disk" : `${stats.segmentCount} segments on disk`}
              accent="#58A6FF"
            />
            <StatCard
              icon={<ArticleIcon sx={{ fontSize: 18 }} />}
              label="WAL size"
              value={fmtBytes(stats.walBytes)}
              sub="Write-ahead log"
              accent="#D29922"
            />
            <StatCard
              icon={<HistoryIcon sx={{ fontSize: 18 }} />}
              label="Query log entries"
              value={stats.queryLogCount.toLocaleString()}
              sub="Stored in engine"
              accent="#BC8CFF"
            />
          </Box>

          {/* Data directory */}
          <Box sx={{ mb: 4 }}>
            <SectionLabel>Data directory</SectionLabel>
            <Box sx={{
              display: "flex", alignItems: "center", gap: 1.5,
              px: 2, py: 1.25,
              bgcolor: "#161B22", border: "1px solid #21262D", borderRadius: 1,
            }}>
              <FolderIcon sx={{ fontSize: 16, color: "#D29922", flexShrink: 0 }} />
              <Typography sx={{ fontFamily: "monospace", fontSize: "0.8rem", color: "#E6EDF3", wordBreak: "break-all" }}>
                {stats.dataDir}
              </Typography>
            </Box>
          </Box>

          {/* SST segments table */}
          <Box>
            <SectionLabel>SST segments</SectionLabel>
            {stats.segments.length === 0 ? (
              <Box sx={{
                px: 2, py: 3, textAlign: "center",
                bgcolor: "#161B22", border: "1px solid #21262D", borderRadius: 1,
              }}>
                <Typography sx={{ fontSize: "0.8rem", color: "#484F58", fontStyle: "italic" }}>
                  No SST segments yet — data is in the memtable
                </Typography>
              </Box>
            ) : (
              <TableContainer sx={{ bgcolor: "#161B22", border: "1px solid #21262D", borderRadius: 1 }}>
                <Table size="small">
                  <TableHead>
                    <TableRow>
                      <TableCell>File</TableCell>
                      <TableCell align="right">Size</TableCell>
                      <TableCell align="right">Entries</TableCell>
                      <TableCell align="right">Tombstones</TableCell>
                      <TableCell align="right">Version</TableCell>
                      <TableCell align="right">Created</TableCell>
                    </TableRow>
                  </TableHead>
                  <TableBody>
                    {stats.segments.map((seg) => {
                      const liveEntries = (seg.entries ?? 0) - (seg.tombstones ?? 0);
                      const tombPct = seg.entries
                        ? Math.round(((seg.tombstones ?? 0) / seg.entries) * 100)
                        : 0;
                      return (
                        <TableRow key={seg.file} hover sx={{ "&:hover": { bgcolor: "rgba(255,255,255,0.03)" } }}>
                          <TableCell>
                            <Typography sx={{ fontFamily: "monospace", fontSize: "0.78rem", color: "#58A6FF" }}>
                              {seg.file}
                            </Typography>
                          </TableCell>
                          <TableCell align="right">
                            <Typography sx={{ fontFamily: "monospace", fontSize: "0.78rem", color: "#E6EDF3" }}>
                              {fmtBytes(seg.bytes)}
                            </Typography>
                          </TableCell>
                          <TableCell align="right">
                            <Typography sx={{ fontFamily: "monospace", fontSize: "0.78rem", color: "#3FB950" }}>
                              {seg.entries != null ? liveEntries.toLocaleString() : "—"}
                            </Typography>
                          </TableCell>
                          <TableCell align="right">
                            <Typography sx={{
                              fontFamily: "monospace", fontSize: "0.78rem",
                              color: tombPct > 20 ? "#F85149" : tombPct > 5 ? "#D29922" : "#8B949E",
                            }}>
                              {seg.tombstones != null
                                ? `${seg.tombstones.toLocaleString()}${tombPct > 0 ? ` (${tombPct}%)` : ""}`
                                : "—"}
                            </Typography>
                          </TableCell>
                          <TableCell align="right">
                            <Typography sx={{ fontFamily: "monospace", fontSize: "0.78rem", color: "#8B949E" }}>
                              {seg.version ?? "—"}
                            </Typography>
                          </TableCell>
                          <TableCell align="right">
                            <Typography sx={{ fontFamily: "monospace", fontSize: "0.78rem", color: "#8B949E" }}>
                              {fmtDate(seg.createdAt ?? 0)}
                            </Typography>
                          </TableCell>
                        </TableRow>
                      );
                    })}
                  </TableBody>
                </Table>
              </TableContainer>
            )}
          </Box>
        </>
      )}

      {!stats && !loading && !error && (
        <Box sx={{ display: "flex", justifyContent: "center", pt: 8 }}>
          <Typography sx={{ fontSize: "0.8rem", color: "#484F58", fontStyle: "italic" }}>
            No data — is the server running?
          </Typography>
        </Box>
      )}
    </Box>
  );
}
