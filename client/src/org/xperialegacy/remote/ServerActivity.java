package org.xperialegacy.remote;

import android.app.AlertDialog;
import android.app.ListActivity;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.res.Configuration;
import android.os.Bundle;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ImageView;
import android.widget.ListView;
import android.widget.TextView;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import org.json.JSONObject;

public final class ServerActivity extends ListActivity {
    private final Map<String, String> servers = new LinkedHashMap<String, String>();
    private final List<String> addresses = new ArrayList<String>();
    private ArrayAdapter<String> rows;
    private boolean busy;
    private boolean closed;
    private Thread worker;
    private SunshineClient activeServer;
    private SunshineClient.Entry activeApp;
    private int reconnects;
    private int previousKeyboard;
    private boolean foreground;
    private final BroadcastReceiver sliderProbe = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            int current = getResources().getConfiguration().hardKeyboardHidden;
            if (current == previousKeyboard) return;
            android.util.Log.i("XperiaSlider", "hardKeyboardHidden=" + current + " foreground=" + foreground);
            previousKeyboard = current;
        }
    };

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        setTitle("Sunshine servers");
        previousKeyboard = getResources().getConfiguration().hardKeyboardHidden;
        registerReceiver(sliderProbe, new IntentFilter(Intent.ACTION_CONFIGURATION_CHANGED));
        for (Map.Entry<String, ?> entry : getSharedPreferences("servers", MODE_PRIVATE).getAll().entrySet()) {
            if (entry.getValue() instanceof String) servers.put(entry.getKey(), (String) entry.getValue());
        }
        rows = new ArrayAdapter<String>(this, android.R.layout.simple_list_item_1);
        setListAdapter(rows);
        refresh();
        int saved = addresses.indexOf(getPreferences(MODE_PRIVATE).getString("lastServer", ""));
        if (saved >= 0) setSelection(saved + 3);
    }

    private void refresh() {
        addresses.clear();
        addresses.addAll(servers.keySet());
        rows.clear();
        rows.add("Find servers on the Wi-Fi network");
        rows.add("Add server by IPv4 address");
        rows.add("Settings");
        for (String address : addresses) rows.add(servers.get(address) + "  ·  " + address);
    }

    @Override protected void onListItemClick(ListView list, View view, int position, long id) {
        if (busy) return;
        if (position == 1) {
            editAddress();
        } else if (position == 2) {
            settings();
        } else if (position == 0) {
            lookup(null);
        } else {
            openLibrary(addresses.get(position - 3));
        }
    }

    private void lookup(final String address) {
        busy = true;
        setTitle("Checking Sunshine…");
        worker = new Thread(new Runnable() {
            @Override public void run() {
                final List<SunshineDirectory.Server> found = new ArrayList<SunshineDirectory.Server>();
                String message;
                try {
                    if (address != null) {
                        found.add(SunshineDirectory.identify(address));
                        message = "Server responds.";
                    } else {
                        for (String candidate : SunshineDirectory.candidates()) {
                            if (Thread.currentThread().isInterrupted()) return;
                            try { found.add(SunshineDirectory.identify(candidate)); }
                            catch (Exception ignored) { }
                        }
                        message = found.isEmpty() ? "No server found. You can enter its address manually."
                            : "Select a server to check its connection.";
                    }
                } catch (IllegalArgumentException error) {
                    message = error.getMessage();
                } catch (Exception error) {
                    message = "Sunshine did not respond on this network.";
                }
                final String status = message;
                runOnUiThread(new Runnable() {
                    @Override public void run() {
                        if (closed) return;
                        busy = false;
                        for (SunshineDirectory.Server server : found) {
                            servers.put(server.ip, server.name);
                            getSharedPreferences("servers", MODE_PRIVATE).edit().putString(server.ip, server.name).apply();
                        }
                        if (address != null && !found.isEmpty()) {
                            getPreferences(MODE_PRIVATE).edit().putString("lastServer", found.get(0).ip).apply();
                        }
                        refresh();
                        setTitle("Sunshine servers");
                        if (address != null && !found.isEmpty()) openLibrary(found.get(0).ip);
                        else new AlertDialog.Builder(ServerActivity.this).setMessage(status)
                            .setPositiveButton("OK", null).show();
                    }
                });
            }
        }, "sunshine-directory");
        worker.start();
    }

    private void settings() {
        final boolean inverted = getPreferences(MODE_PRIVATE).getBoolean("invertLeftY", false);
        new AlertDialog.Builder(this).setTitle("Settings")
            .setItems(new String[] {"Video profile", "Left pad Y: " + (inverted ? "Inverted" : "Normal")},
                new android.content.DialogInterface.OnClickListener() {
                    @Override public void onClick(android.content.DialogInterface dialog, int selected) {
                        if (selected == 0) selectProfile();
                        else getPreferences(MODE_PRIVATE).edit().putBoolean("invertLeftY", !inverted).apply();
                    }
                }).setNegativeButton("Back", null).show();
    }

    private void selectProfile() {
        new AlertDialog.Builder(this).setTitle("Video profile")
            .setSingleChoiceItems(new String[] {"Production", "Stable"}, isStable() ? 1 : 0,
                new android.content.DialogInterface.OnClickListener() {
                    @Override public void onClick(android.content.DialogInterface dialog, int selected) {
                        getPreferences(MODE_PRIVATE).edit().putBoolean("stable", selected == 1).apply();
                        dialog.dismiss();
                    }
                }).setNegativeButton("Back", null).show();
    }

    private boolean isStable() { return getPreferences(MODE_PRIVATE).getBoolean("stable", false); }

    private interface NetworkAction { void run() throws Exception; }

    private void network(final NetworkAction action) {
        if (busy) return;
        busy = true;
        setTitle("Connecting to Sunshine…");
        worker = new Thread(new Runnable() {
            @Override public void run() {
                try { action.run(); }
                catch (Exception error) {
                    display(new Runnable() {
                        @Override public void run() {
                            new AlertDialog.Builder(ServerActivity.this).setMessage("Sunshine connection failed. Check the server and try again.")
                                .setPositiveButton("OK", null).show();
                        }
                    });
                    android.util.Log.w("XperiaSetup", "control_plane_failed=" + error.getClass().getSimpleName());
                } catch (UnsatisfiedLinkError error) {
                    display(new Runnable() {
                        @Override public void run() {
                            new AlertDialog.Builder(ServerActivity.this).setMessage("Authenticated connection library is unavailable.")
                                .setPositiveButton("OK", null).show();
                        }
                    });
                }
            }
        }, "sunshine-control");
        worker.start();
    }

    private void display(final Runnable action) {
        runOnUiThread(new Runnable() {
            @Override public void run() {
                if (closed) return;
                busy = false;
                setTitle("Sunshine servers");
                action.run();
            }
        });
    }

    private void openLibrary(final String ip) {
        network(new NetworkAction() {
            @Override public void run() throws Exception {
                final SunshineClient client = new SunshineClient(getApplicationContext(), ip);
                if (client.isPaired()) showLibrary(client);
                else display(new Runnable() {
                    @Override public void run() { offerPairing(client); }
                });
                getPreferences(MODE_PRIVATE).edit().putString("lastServer", ip).apply();
            }
        });
    }

    private void offerPairing(final SunshineClient client) {
        final String pin = SunshineClient.generatePin();
        new AlertDialog.Builder(this).setTitle("Pair with Sunshine")
            .setMessage("Select Start pairing, then enter " + pin + " in the Sunshine web dashboard.")
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Start pairing", new android.content.DialogInterface.OnClickListener() {
                @Override public void onClick(android.content.DialogInterface dialog, int button) {
                    network(new NetworkAction() {
                        @Override public void run() throws Exception {
                            client.pair(pin);
                            showLibrary(client);
                        }
                    });
                }
            }).show();
    }

    private void showLibrary(final SunshineClient client) throws Exception {
        final ArrayList<SunshineClient.Entry> apps = client.applications();
        final String[] titles = new String[apps.size()];
        for (int i = 0; i < apps.size(); i++) titles[i] = apps.get(i).title;
        display(new Runnable() {
            @Override public void run() {
                new AlertDialog.Builder(ServerActivity.this).setTitle("Sunshine library")
                    .setItems(titles, new android.content.DialogInterface.OnClickListener() {
                        @Override public void onClick(android.content.DialogInterface dialog, int selected) {
                            gameDetails(client, apps.get(selected));
                        }
                    }).setNegativeButton("Back", null).show();
            }
        });
    }

    private void gameDetails(final SunshineClient client, final SunshineClient.Entry app) {
        network(new NetworkAction() {
            @Override public void run() {
                final android.graphics.Bitmap cover = client.cover(app);
                display(new Runnable() {
                    @Override public void run() {
                        AlertDialog.Builder details = new AlertDialog.Builder(ServerActivity.this).setTitle(app.title)
                            .setNegativeButton("Back", null)
                            .setPositiveButton("Play", new android.content.DialogInterface.OnClickListener() {
                                @Override public void onClick(android.content.DialogInterface dialog, int button) {
                                    reconnects = 0;
                                    launch(client, app);
                                }
                            });
                        if (cover != null) {
                            ImageView preview = new ImageView(ServerActivity.this);
                            preview.setImageBitmap(cover);
                            preview.setAdjustViewBounds(true);
                            preview.setMaxHeight(160);
                            details.setView(preview);
                        }
                        details.show();
                    }
                });
            }
        });
    }

    private void launch(final SunshineClient client, final SunshineClient.Entry app) {
        final boolean stable = isStable();
        final boolean invertLeftY = getPreferences(MODE_PRIVATE).getBoolean("invertLeftY", false);
        network(new NetworkAction() {
            @Override public void run() throws Exception {
                final JSONObject setup = client.launch(app, stable).put("invert_left_y", invertLeftY);
                display(new Runnable() {
                    @Override public void run() {
                        String token = RemoteActivity.queueLocalSession(setup);
                        Intent intent = new Intent(ServerActivity.this, RemoteActivity.class);
                        intent.setAction("org.xperialegacy.remote.LOCAL_SESSION");
                        intent.putExtra("session_token", token);
                        intent.addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
                        activeServer = client;
                        activeApp = app;
                        startActivityForResult(intent, 1);
                    }
                });
            }
        });
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != 1 || result != RESULT_FIRST_USER || activeServer == null || closed) return;
        if (reconnects < 2) {
            reconnects++;
            launch(activeServer, activeApp);
        } else {
            new AlertDialog.Builder(this).setMessage("The stream disconnected. Select the game to try again.")
                .setPositiveButton("OK", null).show();
        }
    }

    private void editAddress() {
        final StringBuilder text = new StringBuilder();
        final AlertDialog dialog = new AlertDialog.Builder(this).setTitle("Server IPv4 address").create();
        LinearLayout keyboard = new LinearLayout(this);
        keyboard.setOrientation(LinearLayout.VERTICAL);
        final TextView address = new TextView(this);
        address.setTextSize(22);
        address.setPadding(12, 4, 12, 4);
        keyboard.addView(address);
        Button first = null;
        String[] keys = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", ".", "Delete", "Connect", "Cancel"};
        LinearLayout row = null;
        for (int i = 0; i < keys.length; i++) {
            if (i % 4 == 0) {
                row = new LinearLayout(this);
                keyboard.addView(row);
            }
            final String key = keys[i];
            Button button = new Button(this);
            if (first == null) first = button;
            button.setText(key);
            row.addView(button, new LinearLayout.LayoutParams(0, -2, 1));
            button.setOnClickListener(new View.OnClickListener() {
                @Override public void onClick(View view) {
                    if ("Cancel".equals(key)) dialog.dismiss();
                    else if ("Connect".equals(key)) {
                        try {
                            String ip = SunshineDirectory.privateAddress(text.toString());
                            dialog.dismiss();
                            lookup(ip);
                        } catch (IllegalArgumentException error) { address.setError(error.getMessage()); }
                    } else if ("Delete".equals(key)) {
                        if (text.length() > 0) text.deleteCharAt(text.length() - 1);
                    } else if (text.length() < 15) text.append(key);
                    address.setText(text.toString());
                }
            });
        }
        dialog.setView(keyboard);
        dialog.show();
        first.requestFocus();
    }

    @Override protected void onResume() {
        super.onResume();
        foreground = true;
    }

    @Override protected void onPause() {
        foreground = false;
        super.onPause();
    }

    @Override protected void onDestroy() {
        unregisterReceiver(sliderProbe);
        closed = true;
        if (worker != null) worker.interrupt();
        super.onDestroy();
    }
}
