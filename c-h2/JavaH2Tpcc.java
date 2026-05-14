import java.io.*;
import java.sql.*;
import java.util.Random;

/**
 * Java golden reference for c-h2 TPC-C benchmark equivalence testing.
 * Uses H2 in-memory database via JDBC with deterministic Random seed.
 */
public class JavaH2Tpcc {
    static final String[] SYLLABLES = {
        "BAR", "OUGHT", "ABLE", "PRI", "PRES", "ESE", "ANTI", "CALLY", "ATION", "EING"
    };
    static final int DIST_PER_WH = 10, CUST_PER_DIST = 3000, NUM_ITEMS = 100000;
    static final int ORD_PER_DIST = 3000, NEWORD_PER_DIST = 900;

    static Random rng;
    static Connection conn;
    static int numWarehouses;
    static long rowsInserted, rowsUpdated, rowsDeleted, rollbacks;

    static String lastName(int num) {
        return SYLLABLES[num / 100] + SYLLABLES[(num / 10) % 10] + SYLLABLES[num % 10];
    }

    static int nurand(int A, int x, int y) {
        return (((rng.nextInt(A + 1) | (x + rng.nextInt(y - x + 1))) + 42) % (y - x + 1)) + x;
    }

    static String randomString(int minLen, int maxLen) {
        int len = minLen + rng.nextInt(maxLen - minLen + 1);
        char[] buf = new char[len];
        for (int i = 0; i < len; i++) buf[i] = (char)('a' + rng.nextInt(26));
        return new String(buf);
    }

    static String randomZip() {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < 4; i++) sb.append((char)('0' + rng.nextInt(10)));
        sb.append("11111");
        return sb.toString();
    }

    static String randomPhone() {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < 16; i++) sb.append((char)('0' + rng.nextInt(10)));
        return sb.toString();
    }

    static void createSchema() throws SQLException {
        Statement s = conn.createStatement();
        s.execute("CREATE TABLE warehouse (w_id INT PRIMARY KEY, w_name VARCHAR(10), w_street_1 VARCHAR(20), w_street_2 VARCHAR(20), w_city VARCHAR(20), w_state CHAR(2), w_zip CHAR(9), w_tax DOUBLE, w_ytd DOUBLE)");
        s.execute("CREATE TABLE district (d_id INT, d_w_id INT, d_name VARCHAR(10), d_street_1 VARCHAR(20), d_street_2 VARCHAR(20), d_city VARCHAR(20), d_state CHAR(2), d_zip CHAR(9), d_tax DOUBLE, d_ytd DOUBLE, d_next_o_id INT, PRIMARY KEY(d_w_id, d_id))");
        s.execute("CREATE TABLE customer (c_id INT, c_d_id INT, c_w_id INT, c_first VARCHAR(16), c_middle CHAR(2), c_last VARCHAR(16), c_street_1 VARCHAR(20), c_street_2 VARCHAR(20), c_city VARCHAR(20), c_state CHAR(2), c_zip CHAR(9), c_phone CHAR(16), c_since VARCHAR(19), c_credit CHAR(2), c_credit_lim DOUBLE, c_discount DOUBLE, c_balance DOUBLE, c_ytd_payment DOUBLE, c_payment_cnt INT, c_delivery_cnt INT, c_last_order_id INT, c_data VARCHAR(500), PRIMARY KEY(c_w_id, c_d_id, c_id))");
        s.execute("CREATE INDEX idx_cust_name ON customer(c_w_id, c_d_id, c_last, c_id)");
        s.execute("CREATE TABLE history (h_c_id INT, h_c_d_id INT, h_c_w_id INT, h_d_id INT, h_w_id INT, h_date VARCHAR(19), h_amount DOUBLE, h_data VARCHAR(24))");
        s.execute("CREATE TABLE orders (o_id INT, o_d_id INT, o_w_id INT, o_c_id INT, o_entry_d VARCHAR(19), o_carrier_id INT, o_ol_cnt INT, o_all_local INT, PRIMARY KEY(o_w_id, o_d_id, o_id))");
        s.execute("CREATE TABLE new_order (no_o_id INT, no_d_id INT, no_w_id INT, PRIMARY KEY(no_w_id, no_d_id, no_o_id))");
        s.execute("CREATE TABLE order_line (ol_o_id INT, ol_d_id INT, ol_w_id INT, ol_number INT, ol_i_id INT, ol_supply_w_id INT, ol_delivery_d VARCHAR(19), ol_quantity INT, ol_amount DOUBLE, ol_dist_info VARCHAR(24), PRIMARY KEY(ol_w_id, ol_d_id, ol_o_id, ol_number))");
        s.execute("CREATE TABLE item (i_id INT PRIMARY KEY, i_im_id INT, i_name VARCHAR(24), i_price DOUBLE, i_data VARCHAR(50))");
        s.execute("CREATE TABLE stock (s_i_id INT, s_w_id INT, s_quantity INT, s_dist_01 VARCHAR(24), s_dist_02 VARCHAR(24), s_dist_03 VARCHAR(24), s_dist_04 VARCHAR(24), s_dist_05 VARCHAR(24), s_dist_06 VARCHAR(24), s_dist_07 VARCHAR(24), s_dist_08 VARCHAR(24), s_dist_09 VARCHAR(24), s_dist_10 VARCHAR(24), s_ytd INT, s_order_cnt INT, s_remote_cnt INT, s_data VARCHAR(50), PRIMARY KEY(s_w_id, s_i_id))");
        s.close();
    }

    static void populateData() throws SQLException {
        conn.setAutoCommit(false);
        // Items
        PreparedStatement ps = conn.prepareStatement("INSERT INTO item VALUES(?,?,?,?,?)");
        for (int i = 1; i <= NUM_ITEMS; i++) {
            ps.setInt(1, i); ps.setInt(2, 1 + rng.nextInt(10000));
            ps.setString(3, randomString(14, 24));
            ps.setDouble(4, (100 + rng.nextInt(9901)) / 100.0);
            String data = randomString(26, 50);
            if (rng.nextInt(10) == 0) {
                int pos = rng.nextInt(Math.max(data.length() - 8, 1));
                data = data.substring(0, pos) + "ORIGINAL" + data.substring(Math.min(pos + 8, data.length()));
            }
            ps.setString(5, data); ps.addBatch();
            if (i % 10000 == 0) ps.executeBatch();
        }
        ps.executeBatch(); ps.close();

        for (int w = 1; w <= numWarehouses; w++) {
            PreparedStatement wps = conn.prepareStatement("INSERT INTO warehouse VALUES(?,?,?,?,?,?,?,?,?)");
            wps.setInt(1, w); wps.setString(2, randomString(6, 10));
            wps.setString(3, randomString(10, 20)); wps.setString(4, randomString(10, 20));
            wps.setString(5, randomString(10, 20)); wps.setString(6, randomString(2, 2));
            wps.setString(7, randomZip()); wps.setDouble(8, rng.nextInt(2001) / 10000.0);
            wps.setDouble(9, 300000.0); wps.execute(); wps.close();

            for (int d = 1; d <= DIST_PER_WH; d++) {
                PreparedStatement dps = conn.prepareStatement("INSERT INTO district VALUES(?,?,?,?,?,?,?,?,?,?,?)");
                dps.setInt(1, d); dps.setInt(2, w); dps.setString(3, randomString(6, 10));
                dps.setString(4, randomString(10, 20)); dps.setString(5, randomString(10, 20));
                dps.setString(6, randomString(10, 20)); dps.setString(7, randomString(2, 2));
                dps.setString(8, randomZip()); dps.setDouble(9, rng.nextInt(2001) / 10000.0);
                dps.setDouble(10, 30000.0); dps.setInt(11, ORD_PER_DIST + 1);
                dps.execute(); dps.close();

                PreparedStatement cps = conn.prepareStatement("INSERT INTO customer VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
                for (int c = 1; c <= CUST_PER_DIST; c++) {
                    cps.setInt(1, c); cps.setInt(2, d); cps.setInt(3, w);
                    cps.setString(4, randomString(8, 16)); cps.setString(5, "OE");
                    cps.setString(6, c <= 1000 ? lastName(c - 1) : lastName(nurand(255, 0, 999)));
                    cps.setString(7, randomString(10, 20)); cps.setString(8, randomString(10, 20));
                    cps.setString(9, randomString(10, 20)); cps.setString(10, randomString(2, 2));
                    cps.setString(11, randomZip()); cps.setString(12, randomPhone());
                    cps.setString(13, "2024-01-01 00:00:00");
                    cps.setString(14, rng.nextInt(10) == 0 ? "BC" : "GC");
                    cps.setDouble(15, 50000.0); cps.setDouble(16, rng.nextInt(5001) / 10000.0);
                    cps.setDouble(17, -10.0); cps.setDouble(18, 10.0);
                    cps.setInt(19, 1); cps.setInt(20, 0); cps.setInt(21, 0);
                    cps.setString(22, randomString(300, 500));
                    cps.addBatch();
                }
                cps.executeBatch(); cps.close();
            }

            PreparedStatement sps = conn.prepareStatement("INSERT INTO stock VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
            for (int i = 1; i <= NUM_ITEMS; i++) {
                sps.setInt(1, i); sps.setInt(2, w); sps.setInt(3, 10 + rng.nextInt(91));
                for (int dd = 0; dd < 10; dd++) sps.setString(4 + dd, randomString(24, 24));
                sps.setInt(14, 0); sps.setInt(15, 0); sps.setInt(16, 0);
                String data = randomString(26, 50);
                if (rng.nextInt(10) == 0) {
                    int pos = rng.nextInt(Math.max(data.length() - 8, 1));
                    data = data.substring(0, pos) + "ORIGINAL" + data.substring(Math.min(pos + 8, data.length()));
                }
                sps.setString(17, data); sps.addBatch();
                if (i % 10000 == 0) sps.executeBatch();
            }
            sps.executeBatch(); sps.close();

            for (int d = 1; d <= DIST_PER_WH; d++) {
                int[] perm = new int[CUST_PER_DIST];
                for (int i = 0; i < CUST_PER_DIST; i++) perm[i] = i + 1;
                for (int i = CUST_PER_DIST - 1; i > 0; i--) {
                    int j = rng.nextInt(i + 1);
                    int tmp = perm[i]; perm[i] = perm[j]; perm[j] = tmp;
                }
                for (int o = 1; o <= ORD_PER_DIST; o++) {
                    int cid = perm[o - 1];
                    int carrierId = (o < ORD_PER_DIST - NEWORD_PER_DIST + 1) ? 1 + rng.nextInt(10) : 0;
                    int olCnt = 5 + rng.nextInt(11);
                    PreparedStatement ops = conn.prepareStatement("INSERT INTO orders VALUES(?,?,?,?,?,?,?,?)");
                    ops.setInt(1, o); ops.setInt(2, d); ops.setInt(3, w); ops.setInt(4, cid);
                    ops.setString(5, "2024-01-01 00:00:00"); ops.setInt(6, carrierId);
                    ops.setInt(7, olCnt); ops.setInt(8, 1); ops.execute(); ops.close();
                    PreparedStatement cup = conn.prepareStatement("UPDATE customer SET c_last_order_id=? WHERE c_w_id=? AND c_d_id=? AND c_id=?");
                    cup.setInt(1, o); cup.setInt(2, w); cup.setInt(3, d); cup.setInt(4, cid); cup.execute(); cup.close();
                    if (o > ORD_PER_DIST - NEWORD_PER_DIST) {
                        PreparedStatement nps = conn.prepareStatement("INSERT INTO new_order VALUES(?,?,?)");
                        nps.setInt(1, o); nps.setInt(2, d); nps.setInt(3, w); nps.execute(); nps.close();
                    }
                    PreparedStatement olps = conn.prepareStatement("INSERT INTO order_line VALUES(?,?,?,?,?,?,?,?,?,?)");
                    for (int ol = 1; ol <= olCnt; ol++) {
                        olps.setInt(1, o); olps.setInt(2, d); olps.setInt(3, w); olps.setInt(4, ol);
                        olps.setInt(5, 1 + rng.nextInt(NUM_ITEMS)); olps.setInt(6, w);
                        olps.setString(7, (o < ORD_PER_DIST - NEWORD_PER_DIST + 1) ? "2024-01-01 00:00:00" : "");
                        olps.setInt(8, 5);
                        olps.setDouble(9, (o < ORD_PER_DIST - NEWORD_PER_DIST + 1) ? 0.0 : (1 + rng.nextInt(999999)) / 100.0);
                        olps.setString(10, randomString(24, 24)); olps.addBatch();
                    }
                    olps.executeBatch(); olps.close();
                }
                PreparedStatement hps = conn.prepareStatement("INSERT INTO history VALUES(?,?,?,?,?,?,?,?)");
                for (int c = 1; c <= CUST_PER_DIST; c++) {
                    hps.setInt(1, c); hps.setInt(2, d); hps.setInt(3, w);
                    hps.setInt(4, d); hps.setInt(5, w);
                    hps.setString(6, "2024-01-01 00:00:00"); hps.setDouble(7, 10.0);
                    hps.setString(8, "init"); hps.addBatch();
                }
                hps.executeBatch(); hps.close();
            }
        }
        conn.commit(); conn.setAutoCommit(true);
    }

    /* Transaction type selection — must match C exactly */
    static int selectTxnType(Random txnRng) {
        int r = 1 + txnRng.nextInt(1000);
        if (r <= 448) return 0; // NEW_ORDER
        if (r <= 876) return 1; // PAYMENT
        if (r <= 917) return 2; // ORDER_STATUS
        if (r <= 962) return 3; // DELIVERY
        return 4; // STOCK_LEVEL
    }

    static String txnNewOrder(Random txnRng) throws SQLException {
        int wId = 1 + txnRng.nextInt(numWarehouses);
        int dId = 1 + txnRng.nextInt(DIST_PER_WH);
        int cId = nurandWith(txnRng, 1023, 1, CUST_PER_DIST);
        PreparedStatement ps = conn.prepareStatement("SELECT d_tax, d_next_o_id FROM district WHERE d_w_id=? AND d_id=?");
        ps.setInt(1, wId); ps.setInt(2, dId); ResultSet rs = ps.executeQuery(); rs.next();
        double dTax = rs.getDouble(1); int oId = rs.getInt(2); rs.close(); ps.close();
        ps = conn.prepareStatement("UPDATE district SET d_next_o_id=? WHERE d_w_id=? AND d_id=?");
        ps.setInt(1, oId + 1); ps.setInt(2, wId); ps.setInt(3, dId); ps.executeUpdate(); ps.close();
        rowsUpdated++;
        ps = conn.prepareStatement("SELECT w_tax FROM warehouse WHERE w_id=?");
        ps.setInt(1, wId); rs = ps.executeQuery(); rs.next(); double wTax = rs.getDouble(1); rs.close(); ps.close();
        ps = conn.prepareStatement("SELECT c_discount FROM customer WHERE c_w_id=? AND c_d_id=? AND c_id=?");
        ps.setInt(1, wId); ps.setInt(2, dId); ps.setInt(3, cId); rs = ps.executeQuery(); rs.next();
        double cDiscount = rs.getDouble(1); rs.close(); ps.close();
        int olCnt = 5 + txnRng.nextInt(11);
        double total = 0; boolean rollback = false;
        for (int ol = 1; ol <= olCnt; ol++) {
            int iId = nurandWith(txnRng, 8191, 1, NUM_ITEMS);
            if (ol == olCnt && txnRng.nextInt(100) == 0) { iId = -1; rollback = true; }
            int supplyWId = wId;
            if (numWarehouses > 1 && txnRng.nextInt(100) == 0) {
                do { supplyWId = 1 + txnRng.nextInt(numWarehouses); } while (supplyWId == wId);
            }
            int qty = 1 + txnRng.nextInt(10);
            if (rollback && ol == olCnt) break;
            ps = conn.prepareStatement("SELECT i_price FROM item WHERE i_id=?");
            ps.setInt(1, iId); rs = ps.executeQuery();
            if (!rs.next()) { rs.close(); ps.close(); rollback = true; break; }
            double iPrice = rs.getDouble(1); rs.close(); ps.close();
            ps = conn.prepareStatement("SELECT s_quantity, s_dist_" + String.format("%02d", dId) + " FROM stock WHERE s_w_id=? AND s_i_id=?");
            ps.setInt(1, supplyWId); ps.setInt(2, iId); rs = ps.executeQuery();
            if (!rs.next()) { rs.close(); ps.close(); continue; }
            int sQty = rs.getInt(1); String distInfo = rs.getString(2); rs.close(); ps.close();
            sQty -= qty; if (sQty < 10) sQty += 91;
            ps = conn.prepareStatement("UPDATE stock SET s_quantity=?, s_ytd=s_ytd+?, s_order_cnt=s_order_cnt+1" +
                (supplyWId != wId ? ", s_remote_cnt=s_remote_cnt+1" : "") + " WHERE s_w_id=? AND s_i_id=?");
            ps.setInt(1, sQty); ps.setInt(2, qty); ps.setInt(3, supplyWId); ps.setInt(4, iId);
            ps.executeUpdate(); ps.close(); rowsUpdated++;
            double olAmount = qty * iPrice; total += olAmount;
            ps = conn.prepareStatement("INSERT INTO order_line VALUES(?,?,?,?,?,?,?,?,?,?)");
            ps.setInt(1, oId); ps.setInt(2, dId); ps.setInt(3, wId); ps.setInt(4, ol);
            ps.setInt(5, iId); ps.setInt(6, supplyWId); ps.setString(7, "");
            ps.setInt(8, qty); ps.setDouble(9, olAmount); ps.setString(10, distInfo);
            ps.executeUpdate(); ps.close(); rowsInserted++;
        }
        if (rollback) { rollbacks++; return oId + "," + olCnt + ",0.00,1"; }
        total *= (1.0 - cDiscount) * (1.0 + wTax + dTax);
        ps = conn.prepareStatement("INSERT INTO orders VALUES(?,?,?,?,?,?,?,?)");
        ps.setInt(1, oId); ps.setInt(2, dId); ps.setInt(3, wId); ps.setInt(4, cId);
        ps.setString(5, "2024-01-01 12:00:00"); ps.setInt(6, 0); ps.setInt(7, olCnt); ps.setInt(8, 1);
        ps.executeUpdate(); ps.close(); rowsInserted++;
        ps = conn.prepareStatement("INSERT INTO new_order VALUES(?,?,?)");
        ps.setInt(1, oId); ps.setInt(2, dId); ps.setInt(3, wId); ps.executeUpdate(); ps.close(); rowsInserted++;
        ps = conn.prepareStatement("UPDATE customer SET c_last_order_id=? WHERE c_w_id=? AND c_d_id=? AND c_id=?");
        ps.setInt(1, oId); ps.setInt(2, wId); ps.setInt(3, dId); ps.setInt(4, cId); ps.executeUpdate(); ps.close();
        return oId + "," + olCnt + "," + String.format("%.2f", total) + ",0";
    }

    static String txnPayment(Random txnRng) throws SQLException {
        int wId = 1 + txnRng.nextInt(numWarehouses);
        int dId = 1 + txnRng.nextInt(DIST_PER_WH);
        double hAmount = (100 + txnRng.nextInt(499901)) / 100.0;
        boolean byName = (1 + txnRng.nextInt(100)) <= 60;
        PreparedStatement ps = conn.prepareStatement("UPDATE warehouse SET w_ytd=w_ytd+? WHERE w_id=?");
        ps.setDouble(1, hAmount); ps.setInt(2, wId); ps.executeUpdate(); ps.close();
        ps = conn.prepareStatement("SELECT w_name FROM warehouse WHERE w_id=?");
        ps.setInt(1, wId); ResultSet rs = ps.executeQuery(); rs.next(); String wName = rs.getString(1); rs.close(); ps.close();
        ps = conn.prepareStatement("UPDATE district SET d_ytd=d_ytd+? WHERE d_w_id=? AND d_id=?");
        ps.setDouble(1, hAmount); ps.setInt(2, wId); ps.setInt(3, dId); ps.executeUpdate(); ps.close();
        ps = conn.prepareStatement("SELECT d_name FROM district WHERE d_w_id=? AND d_id=?");
        ps.setInt(1, wId); ps.setInt(2, dId); rs = ps.executeQuery(); rs.next(); String dName = rs.getString(1); rs.close(); ps.close();
        rowsUpdated += 2;
        int cId; double newBalance;
        if (byName) {
            String last = lastName(nurandWith(txnRng, 255, 0, 999));
            ps = conn.prepareStatement("SELECT c_id FROM customer WHERE c_w_id=? AND c_d_id=? AND c_last=? ORDER BY c_id");
            ps.setInt(1, wId); ps.setInt(2, dId); ps.setString(3, last);
            rs = ps.executeQuery();
            java.util.List<Integer> ids = new java.util.ArrayList<>();
            while (rs.next()) ids.add(rs.getInt(1));
            rs.close(); ps.close();
            if (ids.isEmpty()) return "0,0.000000";
            cId = ids.get(ids.size() / 2);
        } else {
            cId = nurandWith(txnRng, 1023, 1, CUST_PER_DIST);
        }
        ps = conn.prepareStatement("UPDATE customer SET c_balance=c_balance-?, c_ytd_payment=c_ytd_payment+?, c_payment_cnt=c_payment_cnt+1 WHERE c_w_id=? AND c_d_id=? AND c_id=?");
        ps.setDouble(1, hAmount); ps.setDouble(2, hAmount); ps.setInt(3, wId); ps.setInt(4, dId); ps.setInt(5, cId);
        ps.executeUpdate(); ps.close(); rowsUpdated++;
        ps = conn.prepareStatement("SELECT c_balance FROM customer WHERE c_w_id=? AND c_d_id=? AND c_id=?");
        ps.setInt(1, wId); ps.setInt(2, dId); ps.setInt(3, cId);
        rs = ps.executeQuery(); rs.next(); newBalance = rs.getDouble(1); rs.close(); ps.close();
        ps = conn.prepareStatement("INSERT INTO history VALUES(?,?,?,?,?,?,?,?)");
        ps.setInt(1, cId); ps.setInt(2, dId); ps.setInt(3, wId); ps.setInt(4, dId); ps.setInt(5, wId);
        ps.setString(6, "2024-01-01 12:00:00"); ps.setDouble(7, hAmount);
        ps.setString(8, wName.substring(0, Math.min(4, wName.length())) + " " + dName.substring(0, Math.min(4, dName.length())));
        ps.executeUpdate(); ps.close(); rowsInserted++;
        return cId + "," + String.format("%.6f", newBalance);
    }

    static String txnOrderStatus(Random txnRng) throws SQLException {
        int wId = 1 + txnRng.nextInt(numWarehouses);
        int dId = 1 + txnRng.nextInt(DIST_PER_WH);
        boolean byName = (1 + txnRng.nextInt(100)) <= 60;
        int cId;
        if (byName) {
            String last = lastName(nurandWith(txnRng, 255, 0, 999));
            PreparedStatement ps = conn.prepareStatement("SELECT c_id FROM customer WHERE c_w_id=? AND c_d_id=? AND c_last=? ORDER BY c_id");
            ps.setInt(1, wId); ps.setInt(2, dId); ps.setString(3, last);
            ResultSet rs = ps.executeQuery();
            java.util.List<Integer> ids = new java.util.ArrayList<>();
            while (rs.next()) ids.add(rs.getInt(1));
            rs.close(); ps.close();
            if (ids.isEmpty()) return "0,0,0";
            cId = ids.get(ids.size() / 2);
        } else {
            cId = nurandWith(txnRng, 1023, 1, CUST_PER_DIST);
        }
        PreparedStatement ps = conn.prepareStatement("SELECT c_last_order_id FROM customer WHERE c_w_id=? AND c_d_id=? AND c_id=?");
        ps.setInt(1, wId); ps.setInt(2, dId); ps.setInt(3, cId);
        ResultSet rs = ps.executeQuery();
        if (!rs.next()) { rs.close(); ps.close(); return cId + ",0,0"; }
        int oId = rs.getInt(1); rs.close(); ps.close();
        if (oId <= 0) return cId + ",0,0";
        ps = conn.prepareStatement("SELECT o_ol_cnt FROM orders WHERE o_w_id=? AND o_d_id=? AND o_id=?");
        ps.setInt(1, wId); ps.setInt(2, dId); ps.setInt(3, oId);
        rs = ps.executeQuery();
        if (!rs.next()) { rs.close(); ps.close(); return cId + "," + oId + ",0"; }
        int olCnt = rs.getInt(1); rs.close(); ps.close();
        return cId + "," + oId + "," + olCnt;
    }

    static String txnDelivery(Random txnRng) throws SQLException {
        int wId = 1 + txnRng.nextInt(numWarehouses);
        int carrierId = 1 + txnRng.nextInt(10);
        int delivered = 0;
        for (int dId = 1; dId <= DIST_PER_WH; dId++) {
            PreparedStatement ps = conn.prepareStatement("SELECT MIN(no_o_id) FROM new_order WHERE no_w_id=? AND no_d_id=?");
            ps.setInt(1, wId); ps.setInt(2, dId);
            ResultSet rs = ps.executeQuery(); rs.next(); int oId = rs.getInt(1);
            if (rs.wasNull()) { rs.close(); ps.close(); continue; }
            rs.close(); ps.close();
            ps = conn.prepareStatement("DELETE FROM new_order WHERE no_w_id=? AND no_d_id=? AND no_o_id=?");
            ps.setInt(1, wId); ps.setInt(2, dId); ps.setInt(3, oId); ps.executeUpdate(); ps.close(); rowsDeleted++;
            ps = conn.prepareStatement("UPDATE orders SET o_carrier_id=? WHERE o_w_id=? AND o_d_id=? AND o_id=?");
            ps.setInt(1, carrierId); ps.setInt(2, wId); ps.setInt(3, dId); ps.setInt(4, oId);
            ps.executeUpdate(); ps.close(); rowsUpdated++;
            ps = conn.prepareStatement("SELECT o_c_id, o_ol_cnt FROM orders WHERE o_w_id=? AND o_d_id=? AND o_id=?");
            ps.setInt(1, wId); ps.setInt(2, dId); ps.setInt(3, oId);
            rs = ps.executeQuery(); rs.next(); int oCid = rs.getInt(1); int olCnt = rs.getInt(2); rs.close(); ps.close();
            double total = 0;
            for (int ol = 1; ol <= olCnt; ol++) {
                ps = conn.prepareStatement("SELECT ol_amount FROM order_line WHERE ol_w_id=? AND ol_d_id=? AND ol_o_id=? AND ol_number=?");
                ps.setInt(1, wId); ps.setInt(2, dId); ps.setInt(3, oId); ps.setInt(4, ol);
                rs = ps.executeQuery();
                if (rs.next()) { total += rs.getDouble(1); rowsUpdated++; }
                rs.close(); ps.close();
            }
            ps = conn.prepareStatement("UPDATE customer SET c_balance=c_balance+?, c_delivery_cnt=c_delivery_cnt+1 WHERE c_w_id=? AND c_d_id=? AND c_id=?");
            ps.setDouble(1, total); ps.setInt(2, wId); ps.setInt(3, dId); ps.setInt(4, oCid);
            ps.executeUpdate(); ps.close(); rowsUpdated++;
            delivered++;
        }
        return String.valueOf(delivered);
    }

    static String txnStockLevel(Random txnRng) throws SQLException {
        int wId = 1 + txnRng.nextInt(numWarehouses);
        int dId = 1 + txnRng.nextInt(DIST_PER_WH);
        int threshold = 10 + txnRng.nextInt(11);
        PreparedStatement ps = conn.prepareStatement("SELECT d_next_o_id FROM district WHERE d_w_id=? AND d_id=?");
        ps.setInt(1, wId); ps.setInt(2, dId); ResultSet rs = ps.executeQuery(); rs.next();
        int nextOId = rs.getInt(1); rs.close(); ps.close();
        int oIdHi = nextOId - 1, oIdLo = Math.max(oIdHi - 20, 1);
        ps = conn.prepareStatement("SELECT COUNT(DISTINCT ol_i_id) FROM order_line, stock WHERE ol_w_id=? AND ol_d_id=? AND ol_o_id BETWEEN ? AND ? AND s_w_id=ol_w_id AND s_i_id=ol_i_id AND s_quantity < ?");
        ps.setInt(1, wId); ps.setInt(2, dId); ps.setInt(3, oIdLo); ps.setInt(4, oIdHi); ps.setInt(5, threshold);
        rs = ps.executeQuery(); rs.next(); int low = rs.getInt(1); rs.close(); ps.close();
        return String.valueOf(low);
    }

    static int nurandWith(Random r, int A, int x, int y) {
        return (((r.nextInt(A + 1) | (x + r.nextInt(y - x + 1))) + 42) % (y - x + 1)) + x;
    }

    public static void main(String[] args) throws Exception {
        if (args.length < 4) {
            System.err.println("Usage: JavaH2Tpcc <warehouses> <transactions> <output.tsv> <stats.json> [seed]");
            System.exit(1);
        }
        numWarehouses = Integer.parseInt(args[0]);
        int transactions = Integer.parseInt(args[1]);
        String outPath = args[2], statsPath = args[3];
        long seed = args.length > 4 ? Long.parseLong(args[4]) : 42;

        rng = new Random(seed);
        conn = DriverManager.getConnection("jdbc:h2:mem:tpcc;DB_CLOSE_DELAY=-1");
        createSchema();
        System.out.println("Populating data...");
        populateData();
        System.out.println("Running transactions...");

        Random txnRng = new Random(seed + 1000);
        PrintWriter out = new PrintWriter(new FileWriter(outPath));
        out.println("txn_id\ttxn_type\tresult");
        long[] counts = new long[5];

        for (int t = 0; t < transactions; t++) {
            int type = selectTxnType(txnRng);
            String result;
            switch (type) {
                case 0: result = txnNewOrder(txnRng); counts[0]++; out.println(t + "\tnew_order\t" + result); break;
                case 1: result = txnPayment(txnRng); counts[1]++; out.println(t + "\tpayment\t" + result); break;
                case 2: result = txnOrderStatus(txnRng); counts[2]++; out.println(t + "\torder_status\t" + result); break;
                case 3: result = txnDelivery(txnRng); counts[3]++; out.println(t + "\tdelivery\t" + result); break;
                default: result = txnStockLevel(txnRng); counts[4]++; out.println(t + "\tstock_level\t" + result); break;
            }
        }
        out.close();

        long totalTxns = counts[0] + counts[1] + counts[2] + counts[3] + counts[4];
        PrintWriter stats = new PrintWriter(new FileWriter(statsPath));
        stats.printf("{\n  \"benchmark\": \"h2\",\n  \"language\": \"java\",\n");
        stats.printf("  \"counters\": {\n");
        stats.printf("    \"transactions_executed\": %d,\n", totalTxns);
        stats.printf("    \"new_orders\": %d,\n", counts[0]);
        stats.printf("    \"payments\": %d,\n", counts[1]);
        stats.printf("    \"order_status\": %d,\n", counts[2]);
        stats.printf("    \"deliveries\": %d,\n", counts[3]);
        stats.printf("    \"stock_levels\": %d,\n", counts[4]);
        stats.printf("    \"new_order_rollbacks\": %d,\n", rollbacks);
        stats.printf("    \"rows_inserted\": %d,\n", rowsInserted);
        stats.printf("    \"rows_updated\": %d,\n", rowsUpdated);
        stats.printf("    \"rows_deleted\": %d\n", rowsDeleted);
        stats.printf("  }\n}\n");
        stats.close();
        conn.close();
        System.out.println("Done. Wrote " + outPath + " and " + statsPath);
    }
}
