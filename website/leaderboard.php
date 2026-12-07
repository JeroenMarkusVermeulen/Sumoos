<?php include 'inc/header.php'; ?>

<section class="page-header">
    <h1>Arena Leaderboard</h1>
    <p>Tournament standings layout for the Sumoos combat robotics arena.</p>
</section>

<section class="content-section">
    <div class="lb-offline-bar">
        <div class="lb-offline-status">
            <span class="status-dot-offline"></span>
            <span>No Hardware Connected</span>
        </div>
        <p>Live score tracking requires an ESP32 or Raspberry Pi connection. Match rankings will appear here once wireless hardware is integrated.</p>
    </div>

    <!-- Top 3 Podium -->
    <div class="podium-grid">
        <div class="podium-card">
            <span class="podium-rank">2ND PLACE</span>
            <h3>&mdash;</h3>
            <span class="podium-mode">Awaiting data</span>
            <div class="podium-stats">
                <div><strong>0</strong><span>Points</span></div>
                <div><strong>0-0</strong><span>W-L</span></div>
                <div><strong>0%</strong><span>Win Rate</span></div>
            </div>
        </div>

        <div class="podium-card podium-first">
            <span class="podium-rank">1ST PLACE</span>
            <h3>&mdash;</h3>
            <span class="podium-mode">Awaiting data</span>
            <div class="podium-stats">
                <div><strong>0</strong><span>Points</span></div>
                <div><strong>0-0</strong><span>W-L</span></div>
                <div><strong>0%</strong><span>Win Rate</span></div>
            </div>
        </div>

        <div class="podium-card">
            <span class="podium-rank">3RD PLACE</span>
            <h3>&mdash;</h3>
            <span class="podium-mode">Awaiting data</span>
            <div class="podium-stats">
                <div><strong>0</strong><span>Points</span></div>
                <div><strong>0-0</strong><span>W-L</span></div>
                <div><strong>0%</strong><span>Win Rate</span></div>
            </div>
        </div>
    </div>

    <!-- Ranglijst Tabel -->
    <div class="leaderboard-card">
        <div class="table-wrapper">
            <table class="leaderboard-table">
                <thead>
                    <tr>
                        <th>Rank</th>
                        <th>Sumobot</th>
                        <th>Mode</th>
                        <th>W / L</th>
                        <th>Win Rate</th>
                        <th>Points</th>
                    </tr>
                </thead>
                <tbody>
                    <tr>
                        <td colspan="6" class="lb-empty-state">
                            <strong>No match results available</strong>
                            <span>Awaiting automated match data from ESP32 / Raspberry Pi hardware.</span>
                        </td>
                    </tr>
                </tbody>
            </table>
        </div>
    </div>
</section>

<?php include 'inc/footer.php'; ?>