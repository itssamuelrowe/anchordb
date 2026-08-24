import Box from "@mui/material/Box";
import Divider from "@mui/material/Divider";
import List from "@mui/material/List";
import ListItemButton from "@mui/material/ListItemButton";
import ListItemIcon from "@mui/material/ListItemIcon";
import ListItemText from "@mui/material/ListItemText";
import Typography from "@mui/material/Typography";
import SearchIcon from "@mui/icons-material/SearchRounded";
import AddIcon from "@mui/icons-material/AddCircleOutlineRounded";
import EditIcon from "@mui/icons-material/EditNoteRounded";
import DeleteIcon from "@mui/icons-material/DeleteOutlineRounded";
import CompressIcon from "@mui/icons-material/CompressRounded";
import StorageIcon from "@mui/icons-material/StorageRounded";

export type Page = "query" | "insert" | "update" | "delete" | "compact";

interface Props {
  current: Page;
  onChange: (p: Page) => void;
  healthy: boolean | null;
}

const NAV: { id: Page; label: string; icon: React.ReactNode }[] = [
  { id: "query",   label: "Query",   icon: <SearchIcon fontSize="small" /> },
  { id: "insert",  label: "Insert",  icon: <AddIcon fontSize="small" /> },
  { id: "update",  label: "Update",  icon: <EditIcon fontSize="small" /> },
  { id: "delete",  label: "Delete",  icon: <DeleteIcon fontSize="small" /> },
  { id: "compact", label: "Compact", icon: <CompressIcon fontSize="small" /> },
];

export default function Sidebar({ current, onChange, healthy }: Props) {
  return (
    <Box sx={{
      width: 220, flexShrink: 0, height: "100vh",
      display: "flex", flexDirection: "column",
      borderRight: "1px solid", borderColor: "divider",
      bgcolor: "background.paper", position: "sticky", top: 0,
    }}>
      <Box sx={{ px: 2.5, py: 2.5, display: "flex", alignItems: "center", gap: 1.25 }}>
        <StorageIcon sx={{ color: "primary.main", fontSize: 22 }} />
        <Typography variant="h6" sx={{ fontSize: "1rem", fontWeight: 700 }}>
          AnchorDB
        </Typography>
      </Box>

      <Divider />

      <Box sx={{ px: 2.5, py: 1.5 }}>
        <Box sx={{
          display: "inline-flex", alignItems: "center", gap: 0.75,
          px: 1.25, py: 0.4, borderRadius: 99,
          bgcolor: healthy === true ? "rgba(16,185,129,0.10)"
            : healthy === false ? "rgba(239,68,68,0.10)"
            : "rgba(107,114,128,0.10)",
        }}>
          <Box sx={{
            width: 6, height: 6, borderRadius: "50%",
            bgcolor: healthy === true ? "success.main"
              : healthy === false ? "error.main" : "text.secondary",
          }} />
          <Typography variant="caption" sx={{ fontWeight: 600, color: "text.secondary" }}>
            {healthy === true ? "Connected" : healthy === false ? "Offline" : "Checking…"}
          </Typography>
        </Box>
      </Box>

      <Divider />

      <List dense sx={{ px: 1, pt: 1, flex: 1 }}>
        {NAV.map(({ id, label, icon }) => (
          <ListItemButton
            key={id}
            selected={current === id}
            onClick={() => onChange(id)}
            sx={{
              borderRadius: 2, mb: 0.25, px: 1.5, py: 0.9,
              "&.Mui-selected": {
                bgcolor: "secondary.main", color: "primary.main",
                "& .MuiListItemIcon-root": { color: "primary.main" },
                "&:hover": { bgcolor: "secondary.main" },
              },
            }}
          >
            <ListItemIcon sx={{ minWidth: 32, color: "text.secondary" }}>
              {icon}
            </ListItemIcon>
            <ListItemText
              primary={label}
              slotProps={{ primary: { fontSize: "0.875rem", fontWeight: 500 } as object }}
            />
          </ListItemButton>
        ))}
      </List>

      <Box sx={{ px: 2.5, py: 2, borderTop: "1px solid", borderColor: "divider" }}>
        <Typography variant="caption" color="text.secondary">
          v1.0.0 · LSM-tree engine
        </Typography>
      </Box>
    </Box>
  );
}
