package net.minecraftserverlauncher.velocity.auth;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

import com.sun.net.httpserver.HttpServer;
import java.io.IOException;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.nio.charset.StandardCharsets;
import java.time.Duration;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicReference;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;

/**
 * HTTP-contract tests for the ticket call. They run a loopback server, so they
 * check the request path, the admin header and the JSON body without a real
 * backend.
 */
class BackendAuthClientTest {

    private HttpServer server;
    private final AtomicInteger requests = new AtomicInteger();
    private final AtomicReference<String> path = new AtomicReference<>();
    private final AtomicReference<String> body = new AtomicReference<>();
    private final AtomicReference<String> admin = new AtomicReference<>();
    private volatile String responseBody = "{\"status\":\"ok\"}";

    @BeforeEach
    void startServer() throws IOException {
        server = HttpServer.create(new InetSocketAddress(InetAddress.getLoopbackAddress(), 0), 0);
        server.createContext("/", exchange -> {
            requests.incrementAndGet();
            path.set(exchange.getRequestURI().getPath());
            body.set(new String(exchange.getRequestBody().readAllBytes(), StandardCharsets.UTF_8));
            admin.set(exchange.getRequestHeaders().getFirst("X-Admin-Token"));
            byte[] out = responseBody.getBytes(StandardCharsets.UTF_8);
            exchange.getResponseHeaders().add("Content-Type", "application/json");
            exchange.sendResponseHeaders(200, out.length);
            exchange.getResponseBody().write(out);
            exchange.close();
        });
        server.start();
    }

    @AfterEach
    void stopServer() {
        server.stop(0);
    }

    private BackendAuthClient client() {
        return new BackendAuthClient(
                "http://127.0.0.1:" + server.getAddress().getPort(), "admin-secret");
    }

    @Test
    void ticketCallUsesTheJoinEndpointAndAdminHeader() throws Exception {
        String ticket = "A".repeat(43);
        boolean valid = client().validateJoinTicket(ticket, "Alice")
                .get(5, TimeUnit.SECONDS).valid();

        assertTrue(valid);
        assertEquals("/api/v1/proxy/join", path.get());
        assertEquals("admin-secret", admin.get());
        assertEquals("{\"ticket\":\"" + ticket + "\",\"username\":\"Alice\"}", body.get());
    }

    @Test
    void denialCarriesTheBanReason() throws Exception {
        responseBody = "{\"status\":\"denied\",\"reason\":\"banned from Minecraft\"}";
        BackendAuthClient.AuthResult result = client().validateJoinTicket("A".repeat(43), "Alice")
                .get(5, TimeUnit.SECONDS);

        assertFalse(result.valid());
        assertEquals("banned from Minecraft", result.reason());
    }

    @Test
    void emptyInputsNeverReachTheBackend() throws Exception {
        BackendAuthClient client = client();
        assertFalse(client.validateJoinTicket("", "Alice").get(5, TimeUnit.SECONDS).valid());
        assertFalse(client.validateJoinTicket("A".repeat(43), "").get(5, TimeUnit.SECONDS).valid());
        assertEquals(0, requests.get());
    }

    @Test
    void unreachableBackendFailsClosed() throws Exception {
        BackendAuthClient client = new BackendAuthClient(
                "http://127.0.0.1:1", "admin-secret");
        long started = System.nanoTime();
        BackendAuthClient.AuthResult result = client.validateJoinTicket("A".repeat(43), "Alice")
                .get(Duration.ofSeconds(8).toMillis(), TimeUnit.MILLISECONDS);
        long elapsedMs = Duration.ofNanos(System.nanoTime() - started).toMillis();

        assertFalse(result.valid());
        assertTrue(elapsedMs < 8000, "client must bound the wait, took " + elapsedMs + " ms");
    }
}
