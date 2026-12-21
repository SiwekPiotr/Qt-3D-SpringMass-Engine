#include "physicsengine3d.h"
#include <QMouseEvent>
#include <QWheelEvent>
#include <QKeyEvent>
#include <cmath>
#include <algorithm>

PhysicsEngine3D::PhysicsEngine3D(QWidget *parent) : QOpenGLWidget(parent),
    groundLevel(-2.0f),
    cameraTarget(0, 0, 0),
    cameraUp(0, 1, 0),
    cameraDistance(25.0f),
    cameraRotation(1, 0, 0, 0),
    currentStiffness(600.0f),
    currentDamping(8.0f),
    currentRestLength(0.3f),
    currentPointMass(1.0f),
    currentPointsPerSide(4)
{
    setFocusPolicy(Qt::StrongFocus);
    createCubeGrid(currentPointsPerSide, currentRestLength);
}

PhysicsEngine3D::~PhysicsEngine3D(){
    makeCurrent();

    sphereVAO.destroy();
    sphereVBO.destroy();
    sphereEBO.destroy();
    sphereInstanceVBO.destroy();

    groundVAO.destroy();
    groundVBO.destroy();

    groundGridVAO.destroy();
    groundGridVBO.destroy();

    springsVAO.destroy();
    springsVBO.destroy();

    delete shaderProgram;

    doneCurrent();
}

void PhysicsEngine3D::initializeGL(){
    initializeOpenGLFunctions();
    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
    glEnable(GL_DEPTH_TEST);

    setupShaders();
    setupSphereBuffers();
    setupGroundBuffers();
    setupSpringBuffers();
}

void PhysicsEngine3D::resizeGL(int w, int h){
    glViewport(0, 0, w, h);
    projection.setToIdentity();
    projection.perspective(45.0f, float(w) / float(h), 0.1f, 100.0f);
}

void PhysicsEngine3D::paintGL(){
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    view.setToIdentity();
    QVector3D cameraPos = cameraRotation.rotatedVector(QVector3D(0, 0, cameraDistance));
    view.lookAt(cameraPos, cameraTarget, cameraUp);

    shaderProgram->bind();
    shaderProgram->setUniformValue("projection", projection);
    shaderProgram->setUniformValue("view", view);
    shaderProgram->setUniformValue("lightPos", QVector3D(5.0f, 5.0f, 5.0f));
    shaderProgram->setUniformValue("lightAmbient", QVector3D(0.5f, 0.5f, 0.5f));
    shaderProgram->setUniformValue("lightDiffuse", QVector3D(0.8f, 0.8f, 0.8f));

    shaderProgram->setUniformValue("useLighting", true);
    shaderProgram->setUniformValue("useVertexColor", false);
    shaderProgram->setUniformValue("useInstancing", false);
    shaderProgram->setUniformValue("objectColor", QVector4D(0.3f, 0.6f, 0.3f, 1.0f));

    groundVAO.bind();
    glDrawArrays(GL_TRIANGLES, 0, groundVertexCount);
    groundVAO.release();

    shaderProgram->setUniformValue("useLighting", false);
    shaderProgram->setUniformValue("useVertexColor", true);
    shaderProgram->setUniformValue("useInstancing", false);

    groundGridVAO.bind();
    glLineWidth(1.0f);
    glDrawArrays(GL_LINES, 0, groundGridVertexCount);
    groundGridVAO.release();

    const auto& springs = system.getSprings();
    const auto& points = system.getPoints();

    lineVertices.clear();
    lineVertices.reserve(springs.size() * 2);

    for(const auto& spring : springs){
        if(spring.pointA < points.size() && spring.pointB < points.size()){
            const QVector3D& posA = points[spring.pointA].position;
            const QVector3D& posB = points[spring.pointB].position;

            float currentLength = posA.distanceToPoint(posB);
            float stretch = currentLength / spring.restLength;

            QVector4D col;
            if(stretch > 1.0f){
                float t = std::min(1.0f, (stretch - 1.0f) * 3.0f);
                col = QVector4D(1.0f, 1.0f - t, 0.0f, 1.0f);
            } else{
                float t = std::min(1.0f, (1.0f - stretch) * 3.0f);
                col = QVector4D(0.0f, t, 1.0f, 1.0f);
            }

            lineVertices.push_back({posA, col});
            lineVertices.push_back({posB, col});
        }
    }

    if(!lineVertices.empty()){
        springsVAO.bind();
        springsVBO.bind();
        springsVBO.allocate(lineVertices.data(), static_cast<int>(lineVertices.size() * sizeof(LineVertex)));

        shaderProgram->setUniformValue("useLighting", false);
        shaderProgram->setUniformValue("useVertexColor", true);
        shaderProgram->setUniformValue("useInstancing", false);

        glLineWidth(2.0f);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(lineVertices.size()));
        springsVAO.release();
    }

    instanceData.clear();
    instanceData.reserve(points.size());

    for(int i = 0; i < points.size(); ++i){
        const auto& point = points[i];
        QVector4D col;

        if(i == selectedPoint){
            col = QVector4D(1.0f, 1.0f, 0.0f, 1.0f);
        } else if(point.position.y() <= groundLevel + 0.1f){
            col = QVector4D(1.0f, 0.5f, 0.0f, 1.0f);
        } else if(point.fixed){
            col = QVector4D(1.0f, 0.0f, 0.0f, 1.0f);
        } else{
            col = QVector4D(0.2f, 0.6f, 1.0f, 1.0f);
        }

        instanceData.push_back({point.position, col});
    }

    if(!instanceData.empty()){
        sphereVAO.bind();
        sphereInstanceVBO.bind();
        sphereInstanceVBO.allocate(instanceData.data(), static_cast<int>(instanceData.size() * sizeof(InstanceData)));

        shaderProgram->setUniformValue("useLighting", true);
        shaderProgram->setUniformValue("useVertexColor", true);
        shaderProgram->setUniformValue("useInstancing", true);

        glDrawElementsInstanced(GL_TRIANGLES, sphereIndexCount, GL_UNSIGNED_INT, nullptr, static_cast<GLsizei>(instanceData.size()));
        sphereVAO.release();
    }

    shaderProgram->release();
}

void PhysicsEngine3D::setupShaders(){
    shaderProgram = new QOpenGLShaderProgram(this);
    if(!shaderProgram->addShaderFromSourceFile(QOpenGLShader::Vertex, ":/vertex.vert")){
        qWarning() << "Vertex shader compilation failed:" << shaderProgram->log();
    }
    if(!shaderProgram->addShaderFromSourceFile(QOpenGLShader::Fragment, ":/fragment.frag")){
        qWarning() << "Fragment shader compilation failed:" << shaderProgram->log();
    }
    if(!shaderProgram->link()){
        qWarning() << "Shader program link failed:" << shaderProgram->log();
    }
}

void PhysicsEngine3D::setupSphereBuffers(){
    std::vector<Vertex> sphereVertices;
    std::vector<GLuint> sphereIndices;
    generateSphereGeometry(0.06f, 16, 16, sphereVertices, sphereIndices);
    sphereIndexCount = static_cast<int>(sphereIndices.size());

    sphereVAO.create();
    sphereVAO.bind();

    sphereVBO.create();
    sphereVBO.bind();
    sphereVBO.allocate(sphereVertices.data(), static_cast<int>(sphereVertices.size() * sizeof(Vertex)));

    shaderProgram->enableAttributeArray(0);
    shaderProgram->setAttributeBuffer(0, GL_FLOAT, offsetof(Vertex, position), 3, sizeof(Vertex));

    shaderProgram->enableAttributeArray(1);
    shaderProgram->setAttributeBuffer(1, GL_FLOAT, offsetof(Vertex, normal), 3, sizeof(Vertex));

    sphereEBO.create();
    sphereEBO.bind();
    sphereEBO.allocate(sphereIndices.data(), static_cast<int>(sphereIndices.size() * sizeof(GLuint)));

    sphereInstanceVBO.create();
    sphereInstanceVBO.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    sphereInstanceVBO.bind();

    shaderProgram->enableAttributeArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(InstanceData), reinterpret_cast<void*>(offsetof(InstanceData, position)));
    glVertexAttribDivisor(3, 1);

    shaderProgram->enableAttributeArray(4);
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(InstanceData), reinterpret_cast<void*>(offsetof(InstanceData, color)));
    glVertexAttribDivisor(4, 1);

    sphereVAO.release();
}

void PhysicsEngine3D::generateSphereGeometry(float radius, int slices, int stacks, std::vector<Vertex>& vertices, std::vector<GLuint>& indices){
    for(int i = 0; i <= stacks; ++i){
        float phi = M_PI * float(i) / float(stacks);
        float sinPhi = std::sin(phi);
        float cosPhi = std::cos(phi);

        for(int j = 0; j <= slices; ++j){
            float theta = 2.0f * M_PI * float(j) / float(slices);
            float sinTheta = std::sin(theta);
            float cosTheta = std::cos(theta);

            QVector3D norm(sinPhi * cosTheta, cosPhi, sinPhi * sinTheta);
            QVector3D pos = norm * radius;

            vertices.push_back({pos, norm.normalized()});
        }
    }

    for(int i = 0; i < stacks; ++i){
        for(int j = 0; j < slices; ++j){
            GLuint first = (i * (slices + 1)) + j;
            GLuint second = first + slices + 1;

            indices.push_back(first);
            indices.push_back(second);
            indices.push_back(first + 1);

            indices.push_back(second);
            indices.push_back(second + 1);
            indices.push_back(first + 1);
        }
    }
}

void PhysicsEngine3D::setupSpringBuffers(){
    springsVAO.create();
    springsVAO.bind();

    springsVBO.create();
    springsVBO.setUsagePattern(QOpenGLBuffer::DynamicDraw);
    springsVBO.bind();

    shaderProgram->enableAttributeArray(0);
    shaderProgram->setAttributeBuffer(0, GL_FLOAT, offsetof(LineVertex, position), 3, sizeof(LineVertex));

    shaderProgram->enableAttributeArray(2);
    shaderProgram->setAttributeBuffer(2, GL_FLOAT, offsetof(LineVertex, color), 4, sizeof(LineVertex));

    springsVAO.release();
}

void PhysicsEngine3D::setupGroundBuffers(){
    std::vector<Vertex> groundVertices;
    std::vector<LineVertex> gridVertices;
    generateGroundGeometry(groundVertices, gridVertices);

    groundVertexCount = static_cast<int>(groundVertices.size());
    groundGridVertexCount = static_cast<int>(gridVertices.size());

    groundVAO.create();
    groundVAO.bind();

    groundVBO.create();
    groundVBO.bind();
    groundVBO.allocate(groundVertices.data(), static_cast<int>(groundVertices.size() * sizeof(Vertex)));

    shaderProgram->enableAttributeArray(0);
    shaderProgram->setAttributeBuffer(0, GL_FLOAT, offsetof(Vertex, position), 3, sizeof(Vertex));

    shaderProgram->enableAttributeArray(1);
    shaderProgram->setAttributeBuffer(1, GL_FLOAT, offsetof(Vertex, normal), 3, sizeof(Vertex));

    groundVAO.release();

    groundGridVAO.create();
    groundGridVAO.bind();

    groundGridVBO.create();
    groundGridVBO.bind();
    groundGridVBO.allocate(gridVertices.data(), static_cast<int>(gridVertices.size() * sizeof(LineVertex)));

    shaderProgram->enableAttributeArray(0);
    shaderProgram->setAttributeBuffer(0, GL_FLOAT, offsetof(LineVertex, position), 3, sizeof(LineVertex));

    shaderProgram->enableAttributeArray(2);
    shaderProgram->setAttributeBuffer(2, GL_FLOAT, offsetof(LineVertex, color), 4, sizeof(LineVertex));

    groundGridVAO.release();
}

void PhysicsEngine3D::generateGroundGeometry(std::vector<Vertex>& vertices, std::vector<LineVertex>& gridVertices){
    float size = 25.0f;
    QVector3D normal(0.0f, 1.0f, 0.0f);

    vertices.push_back({QVector3D(-size, groundLevel, -size), normal});
    vertices.push_back({QVector3D( size, groundLevel, -size), normal});
    vertices.push_back({QVector3D( size, groundLevel,  size), normal});

    vertices.push_back({QVector3D(-size, groundLevel, -size), normal});
    vertices.push_back({QVector3D( size, groundLevel,  size), normal});
    vertices.push_back({QVector3D(-size, groundLevel,  size), normal});

    QVector4D gridColor(0.5f, 0.8f, 0.5f, 1.0f);
    float gridY = groundLevel + 0.005f;

    for(int i = -static_cast<int>(size); i <= static_cast<int>(size); i++){
        gridVertices.push_back({QVector3D(i, gridY, -size), gridColor});
        gridVertices.push_back({QVector3D(i, gridY, size), gridColor});

        gridVertices.push_back({QVector3D(-size, gridY, i), gridColor});
        gridVertices.push_back({QVector3D(size, gridY, i), gridColor});
    }
}

void PhysicsEngine3D::createCubeGrid(int pointsPerSide, float spacing){
    system = SpringMassSystem3D();
    currentRestLength = spacing;

    for(int z = 0; z < pointsPerSide; ++z){
        for(int y = 0; y < pointsPerSide; ++y){
            for(int x = 0; x < pointsPerSide; ++x){
                QVector3D position(
                    (x - (pointsPerSide-1)/2.0f) * spacing,
                    (y - (pointsPerSide-1)/2.0f) * spacing + 3.0f,
                    (z - (pointsPerSide-1)/2.0f) * spacing
                    );
                float mass = currentPointMass;
                bool fixed = false;

                system.addPointMass(PointMass3D(position, mass, fixed));
            }
        }
    }

    int pointsPerLayer = pointsPerSide * pointsPerSide;

    for(int z = 0; z < pointsPerSide; ++z){
        for(int y = 0; y < pointsPerSide; ++y){
            for(int x = 0; x < pointsPerSide; ++x){
                int currentIndex = z * pointsPerLayer + y * pointsPerSide + x;

                if(x < pointsPerSide - 1){
                    int rightIndex = z * pointsPerLayer + y * pointsPerSide + (x + 1);
                    system.addSpring(Spring3D(currentIndex, rightIndex,
                                              spacing, currentStiffness, currentDamping));
                }
                if(y < pointsPerSide - 1){
                    int upIndex = z * pointsPerLayer + (y + 1) * pointsPerSide + x;
                    system.addSpring(Spring3D(currentIndex, upIndex,
                                              spacing, currentStiffness, currentDamping));
                }
                if(z < pointsPerSide - 1){
                    int forwardIndex = (z + 1) * pointsPerLayer + y * pointsPerSide + x;
                    system.addSpring(Spring3D(currentIndex, forwardIndex,
                                              spacing, currentStiffness, currentDamping));
                }

                if(x < pointsPerSide - 1 && y < pointsPerSide - 1){
                    int diagIndex = z * pointsPerLayer + (y + 1) * pointsPerSide + (x + 1);
                    float diagLength = spacing * std::sqrt(2.0f);
                    system.addSpring(Spring3D(currentIndex, diagIndex, diagLength,
                                              currentStiffness * 0.8f, currentDamping * 0.75f));
                }
                if(x > 0 && y < pointsPerSide - 1){
                    int diagIndex = z * pointsPerLayer + (y + 1) * pointsPerSide + (x - 1);
                    float diagLength = spacing * std::sqrt(2.0f);
                    system.addSpring(Spring3D(currentIndex, diagIndex, diagLength,
                                              currentStiffness * 0.8f, currentDamping * 0.75f));
                }

                if(x < pointsPerSide - 1 && z < pointsPerSide - 1){
                    int diagIndex = (z + 1) * pointsPerLayer + y * pointsPerSide + (x + 1);
                    float diagLength = spacing * std::sqrt(2.0f);
                    system.addSpring(Spring3D(currentIndex, diagIndex, diagLength,
                                              currentStiffness * 0.7f, currentDamping * 0.625f));
                }
                if(y < pointsPerSide - 1 && z < pointsPerSide - 1){
                    int diagIndex = (z + 1) * pointsPerLayer + (y + 1) * pointsPerSide + x;
                    float diagLength = spacing * std::sqrt(2.0f);
                    system.addSpring(Spring3D(currentIndex, diagIndex, diagLength,
                                              currentStiffness * 0.7f, currentDamping * 0.625f));
                }

                if(x < pointsPerSide - 1 && y < pointsPerSide - 1 && z < pointsPerSide - 1){
                    int diagIndex = (z + 1) * pointsPerLayer + (y + 1) * pointsPerSide + (x + 1);
                    float diagLength = spacing * std::sqrt(3.0f);
                    system.addSpring(Spring3D(currentIndex, diagIndex, diagLength,
                                              currentStiffness * 0.6f, currentDamping * 0.5f));
                }
            }
        }
    }

    for(int z = 0; z < pointsPerSide; ++z){
        for(int y = 0; y < pointsPerSide; ++y){
            for(int x = 0; x < pointsPerSide; ++x){
                int currentIndex = z * pointsPerLayer + y * pointsPerSide + x;

                if(x < pointsPerSide - 2){
                    int farIndex = z * pointsPerLayer + y * pointsPerSide + (x + 2);
                    system.addSpring(Spring3D(currentIndex, farIndex, spacing * 2.0f,
                                              currentStiffness * 0.4f, currentDamping * 0.375f));
                }
                if(y < pointsPerSide - 2){
                    int farIndex = z * pointsPerLayer + (y + 2) * pointsPerSide + x;
                    system.addSpring(Spring3D(currentIndex, farIndex, spacing * 2.0f,
                                              currentStiffness * 0.4f, currentDamping * 0.375f));
                }
                if(z < pointsPerSide - 2){
                    int farIndex = (z + 2) * pointsPerLayer + y * pointsPerSide + x;
                    system.addSpring(Spring3D(currentIndex, farIndex, spacing * 2.0f,
                                              currentStiffness * 0.4f, currentDamping * 0.375f));
                }
            }
        }
    }
}

void PhysicsEngine3D::resetSystem(){
    if(clothMode){
        createCloth(20, 20, 0.2f);
    } else{
        createCubeGrid(currentPointsPerSide, currentRestLength);
    }

    selectedPoint = -1;
    isDragging = false;
}

void PhysicsEngine3D::handleCollisions(){
    auto& points = system.getPoints();
    const float groundRestitution = 0.4f;
    const float groundFriction = 0.7f;

    const float roomSize = 25.0f;
    const float ceilingHeight = 25.0f;
    const float wallRestitution = 0.6f;
    const float wallFriction = 0.4f;

    for(auto& point : points){
        if(selectedPoint != -1 && &point == &system.getPoints()[selectedPoint]){
            continue;
        }

        if(point.position.y() <= groundLevel){
            point.position.setY(groundLevel);
            point.velocity.setY(-point.velocity.y() * groundRestitution);
            point.velocity.setX(point.velocity.x() * groundFriction);
            point.velocity.setZ(point.velocity.z() * groundFriction);
        }

        if(point.position.y() >= ceilingHeight){
            point.position.setY(ceilingHeight);
            point.velocity.setY(-point.velocity.y() * wallRestitution);
            point.velocity.setX(point.velocity.x() * wallFriction);
            point.velocity.setZ(point.velocity.z() * wallFriction);
        }

        if(point.position.x() <= -roomSize){
            point.position.setX(-roomSize);
            point.velocity.setX(-point.velocity.x() * wallRestitution);
            point.velocity.setY(point.velocity.y() * wallFriction);
            point.velocity.setZ(point.velocity.z() * wallFriction);
        }

        if(point.position.x() >= roomSize){
            point.position.setX(roomSize);
            point.velocity.setX(-point.velocity.x() * wallRestitution);
            point.velocity.setY(point.velocity.y() * wallFriction);
            point.velocity.setZ(point.velocity.z() * wallFriction);
        }

        if(point.position.z() <= -roomSize){
            point.position.setZ(-roomSize);
            point.velocity.setZ(-point.velocity.z() * wallRestitution);
            point.velocity.setX(point.velocity.x() * wallFriction);
            point.velocity.setY(point.velocity.y() * wallFriction);
        }

        if(point.position.z() >= roomSize){
            point.position.setZ(roomSize);
            point.velocity.setZ(-point.velocity.z() * wallRestitution);
            point.velocity.setX(point.velocity.x() * wallFriction);
            point.velocity.setY(point.velocity.y() * wallFriction);
        }

        if(std::abs(point.velocity.y()) < 0.1f) point.velocity.setY(0);
        if(std::abs(point.velocity.x()) < 0.05f) point.velocity.setX(0);
        if(std::abs(point.velocity.z()) < 0.05f) point.velocity.setZ(0);
    }
}

void PhysicsEngine3D::mousePressEvent(QMouseEvent *event){
    lastMousePos = event->pos();

    if(event->button() == Qt::LeftButton){
        selectedPoint = findPointNearMouse(event->pos());
        if(selectedPoint != -1){
            isDragging = true;
            auto& points = system.getPoints();
            QVector3D pointPos = points[selectedPoint].position;
            QVector3D worldPos = screenToWorld(event->pos());
            mouseOffset = pointPos - worldPos;
            heldPosition = pointPos;
            points[selectedPoint].velocity = QVector3D(0, 0, 0);
        } else{
            isRotating = true;
        }
    } else if(event->button() == Qt::RightButton){
        selectedPoint = findPointNearMouse(event->pos());
        if(selectedPoint != -1){
            auto& point = system.getPoints()[selectedPoint];
            point.fixed = !point.fixed;
            point.velocity = QVector3D(0, 0, 0);
            update();
        }
    }
}

void PhysicsEngine3D::mouseMoveEvent(QMouseEvent *event){
    QPoint delta = event->pos() - lastMousePos;

    if(isDragging && selectedPoint != -1){
        auto& points = system.getPoints();

        QVector3D worldPos = screenToWorld(event->pos());

        heldPosition = worldPos + mouseOffset;
        points[selectedPoint].position = heldPosition;
        points[selectedPoint].velocity = QVector3D(0, 0, 0);

        update();
    } else if(isRotating){
        float sensitivity = 0.5f;

        QQuaternion rotX = QQuaternion::fromAxisAndAngle(QVector3D(0, 1, 0), -delta.x() * sensitivity);
        QQuaternion rotY = QQuaternion::fromAxisAndAngle(QVector3D(1, 0, 0), -delta.y() * sensitivity);

        QQuaternion proposedRotation = rotX * rotY * cameraRotation;
        QVector3D proposedCamPos = proposedRotation.rotatedVector(QVector3D(0, 0, cameraDistance));

        if(proposedCamPos.y() >= groundLevel + 0.2f){
            cameraRotation = proposedRotation;
        } else{
            cameraRotation = rotX * cameraRotation;
        }

        update();
    }

    lastMousePos = event->pos();
}

void PhysicsEngine3D::mouseReleaseEvent(QMouseEvent *event){
    if(event->button() == Qt::LeftButton){
        isDragging = false;
        isRotating = false;
        if(selectedPoint != -1){
            selectedPoint = -1;
        }
    }
}

void PhysicsEngine3D::wheelEvent(QWheelEvent *event){
    cameraDistance *= (1.0f - event->angleDelta().y() * 0.001f);
    cameraDistance = std::max(2.0f, std::min(70.0f, cameraDistance));
    update();
}

void PhysicsEngine3D::keyPressEvent(QKeyEvent *event){
    if(event->key() == Qt::Key_R){
        resetSystem();
        update();
    }
}

int PhysicsEngine3D::findPointNearMouse(const QPoint& mousePos, float maxDistance){
    const auto& points = system.getPoints();
    int closestPoint = -1;
    float closestDistance = maxDistance;

    for(int i = 0; i < points.size(); ++i){
        QVector3D screenPos = worldToScreen(points[i].position);
        float distance = QVector2D(screenPos.x() - mousePos.x(), screenPos.y() - mousePos.y()).length();

        if(distance < closestDistance){
            closestDistance = distance;
            closestPoint = i;
        }
    }

    return closestPoint;
}

QVector3D PhysicsEngine3D::screenToWorld(const QPoint& screenPos){
    QVector3D cameraPos = cameraRotation.rotatedVector(QVector3D(0, 0, cameraDistance));
    QVector3D forward = (cameraTarget - cameraPos).normalized();
    QVector3D right = QVector3D::crossProduct(forward, cameraUp).normalized();
    QVector3D up = QVector3D::crossProduct(right, forward).normalized();

    float depth = cameraDistance;
    if(selectedPoint != -1){
        depth = QVector3D::dotProduct(system.getPoints()[selectedPoint].position - cameraPos, forward);
    }

    float scale = depth * 0.41421356f;

    float mouseX = (screenPos.x() - width() / 2.0f) * scale / (height() * 0.5f);
    float mouseY = (height() / 2.0f - screenPos.y()) * scale / (height() * 0.5f);

    QVector3D pointInFront = cameraPos + forward * depth;

    pointInFront += right * mouseX + up * mouseY;

    return pointInFront;
}

QVector3D PhysicsEngine3D::worldToScreen(const QVector3D& worldPos){
    QVector4D clipPos = projection * view * QVector4D(worldPos, 1.0f);

    if(clipPos.w() == 0.0f) return QVector3D();

    QVector3D ndc = clipPos.toVector3D() / clipPos.w();

    return QVector3D(
        (ndc.x() + 1.0f) * 0.5f * width(),
        (1.0f - ndc.y()) * 0.5f * height(),
        ndc.z()
        );
}

void PhysicsEngine3D::updateSimulation(float deltaTime){
    const float subDeltaTime = deltaTime / currentSubsteps;

    for(int step = 0; step < currentSubsteps; step++){
        bool wasFixed = false;
        if(selectedPoint != -1 && isDragging){
            auto& points = system.getPoints();
            wasFixed = points[selectedPoint].fixed;
            points[selectedPoint].fixed = true;
            points[selectedPoint].position = heldPosition;
            points[selectedPoint].velocity = QVector3D(0, 0, 0);
        }
        system.update(subDeltaTime, currentIntegrationMethod);
        if(selectedPoint != -1 && isDragging){
            auto& points = system.getPoints();
            points[selectedPoint].fixed = wasFixed;
            points[selectedPoint].position = heldPosition;
            points[selectedPoint].velocity = QVector3D(0, 0, 0);
        }
        handleCollisions();
    }
    update();
}

void PhysicsEngine3D::setSpringStiffness(float stiffness){
    currentStiffness = stiffness;
    updateSpringParameters();
}

void PhysicsEngine3D::setSpringDamping(float damping){
    currentDamping = damping;
    updateSpringParameters();
}

void PhysicsEngine3D::setSpringRestLength(float restLength){
    currentRestLength = restLength;
    resetSystem();
}

void PhysicsEngine3D::setPointMass(float mass){
    if(mass <= 0.0f) mass = 0.1f;
    currentPointMass = mass;
    auto& points = system.getPoints();
    for(auto& point : points){
        point.mass = currentPointMass;
    }
    update();
}

void PhysicsEngine3D::setPointsPerSide(int count){
    currentPointsPerSide = count;
    resetSystem();
}

void PhysicsEngine3D::setIntegrationMethod(IntegrationMethod method){
    currentIntegrationMethod = method;
}

void PhysicsEngine3D::setSubsteps(int count){
    currentSubsteps = std::max(1, count);
}

void PhysicsEngine3D::updateSpringParameters(){
    auto& springs = system.getSprings();

    for(auto& spring : springs){
        float lengthRatio = spring.restLength / currentRestLength;

        if(std::abs(lengthRatio - 1.0f) < 0.01f){
            spring.stiffness = currentStiffness;
            spring.damping = currentDamping;
        }
        else if(std::abs(lengthRatio - std::sqrt(2.0f)) < 0.01f){
            spring.stiffness = currentStiffness * 0.8f;
            spring.damping = currentDamping * 0.75f;
        }
        else if(std::abs(lengthRatio - std::sqrt(3.0f)) < 0.01f){
            spring.stiffness = currentStiffness * 0.6f;
            spring.damping = currentDamping * 0.5f;
        }
        else if(std::abs(lengthRatio - 2.0f) < 0.01f){
            spring.stiffness = currentStiffness * 0.4f;
            spring.damping = currentDamping * 0.375f;
        }
    }

    update();
}

void PhysicsEngine3D::createCloth(int widthPoints, int heightPoints, float spacing){
    system = SpringMassSystem3D();
    clothMode = true;

    currentRestLength = spacing;

    for(int y = 0; y < heightPoints; ++y){
        for(int x = 0; x < widthPoints; ++x){
            QVector3D position(
                (x - (widthPoints-1)/2.0f) * spacing,
                4.0f - y * spacing * 0.5f,
                (0 - (heightPoints-1)/2.0f) * spacing * 0.5f
                );

            float mass = currentPointMass;
            bool fixed = false;

            if(y == 0){
                fixed = true;
            }

            system.addPointMass(PointMass3D(position, mass, fixed));
        }
    }

    createClothSprings(widthPoints, heightPoints, spacing);

    qDebug() << "Created cloth with" << widthPoints << "x" << heightPoints << "points";
    qDebug() << "Total points:" << widthPoints * heightPoints;
    qDebug() << "Total springs:" << system.getSprings().size();
}

void PhysicsEngine3D::createClothSprings(int widthPoints, int heightPoints, float spacing){
    for(int y = 0; y < heightPoints; ++y){
        for(int x = 0; x < widthPoints; ++x){
            int currentIndex = y * widthPoints + x;

            if(x < widthPoints - 1){
                int rightIndex = y * widthPoints + (x + 1);
                system.addSpring(Spring3D(currentIndex, rightIndex,
                                          spacing, currentStiffness, currentDamping));
            }

            if(y < heightPoints - 1){
                int downIndex = (y + 1) * widthPoints + x;
                system.addSpring(Spring3D(currentIndex, downIndex,
                                          spacing, currentStiffness, currentDamping));
            }
        }
    }

    for(int y = 0; y < heightPoints; ++y){
        for(int x = 0; x < widthPoints; ++x){
            int currentIndex = y * widthPoints + x;

            if(x < widthPoints - 1 && y < heightPoints - 1){
                int diagIndex = (y + 1) * widthPoints + (x + 1);
                float diagLength = spacing * std::sqrt(2.0f);
                system.addSpring(Spring3D(currentIndex, diagIndex, diagLength,
                                          currentStiffness * 0.3f, currentDamping * 0.6f));
            }

            if(x > 0 && y < heightPoints - 1){
                int diagIndex = (y + 1) * widthPoints + (x - 1);
                float diagLength = spacing * std::sqrt(2.0f);
                system.addSpring(Spring3D(currentIndex, diagIndex, diagLength,
                                          currentStiffness * 0.3f, currentDamping * 0.6f));
            }
        }
    }

    for(int y = 0; y < heightPoints; ++y){
        for(int x = 0; x < widthPoints; ++x){
            int currentIndex = y * widthPoints + x;

            if(x < widthPoints - 2){
                int farRightIndex = y * widthPoints + (x + 2);
                system.addSpring(Spring3D(currentIndex, farRightIndex,
                                          spacing * 2.0f, currentStiffness * 0.2f, currentDamping * 0.5f));
            }

            if(y < heightPoints - 2){
                int farDownIndex = (y + 2) * widthPoints + x;
                system.addSpring(Spring3D(currentIndex, farDownIndex,
                                          spacing * 2.0f, currentStiffness * 0.2f, currentDamping * 0.5f));
            }
        }
    }

    for(int y = 0; y < heightPoints; ++y){
        for(int x = 0; x < widthPoints; ++x){
            int currentIndex = y * widthPoints + x;
            if(x < widthPoints - 2 && y < heightPoints - 2){
                int farDiagIndex = (y + 2) * widthPoints + (x + 2);
                float farDiagLength = spacing * std::sqrt(8.0f);
                system.addSpring(Spring3D(currentIndex, farDiagIndex, farDiagLength,
                                          currentStiffness * 0.1f, currentDamping * 0.4f));
            }
        }
    }
}
