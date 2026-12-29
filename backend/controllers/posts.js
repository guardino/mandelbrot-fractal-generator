const execFileSync = require('child_process').execFileSync;
const crypto = require('crypto');
const fs = require('fs');
const path = require("path");
const imageStorageDirectory = require("../image-storage");

const Post = require("../models/post");
const {
  formatCoordinate,
  formatCoordinateForCommand,
  formatCoordinateRange
} = require("../coordinate-format");

const use_80bit_precision  = 1.0e-11;  // 1.0e-13 is the limit
const use_128bit_precision = 1.0e-15;  // 1.0e-16 is the limit

const colorThemes = [
  "bubblegum",
  "candy",
  "cosmic",
  "fire",
  "floral",
  "hot",
  "imperial",
  "ocean",
  "rainbow",
  "volcano"
];

var isWin = process.platform === "win32";

exports.createPost = (req, res, next) => {
  if (!isValidColorTheme(req.body.theme)) {
    return res.status(400).json({ message: "Invalid color theme." });
  }

  imagePath = generateMandelbrot(req);

  const post = new Post({
    parentId: req.body.parentId,
    title: req.body.title,
    xMin: req.body.xMin,
    xMax: req.body.xMax,
    yMin: req.body.yMin,
    yMax: req.body.yMax,
    xC: req.body.xC,
    yC: req.body.yC,
    contours: req.body.contours,
    theme: req.body.theme,
    iterations: req.body.iterations,
    size: req.body.size,
    fractal: req.body.fractal,
    imagePath: imagePath,
    creator: req.userData.userId
  });
  post
    .save()
    .then(createdPost => {
      res.status(201).json({
        message: "Post added successfully",
        post: {
          ...createdPost,
          id: createdPost._id
        }
      });
    })
    .catch(error => {
      res.status(500).json({
        message: "Creating a post failed!"
      });
    });
};

exports.updatePost = (req, res, next) => {
  if (!isValidColorTheme(req.body.theme)) {
    return res.status(400).json({ message: "Invalid color theme." });
  }

  imagePath = generateMandelbrot(req);

  const updatedPost = new Post({
    _id: req.body.id,
    parentId: req.body.parentId,
    title: req.body.title,
    xMin: req.body.xMin,
    xMax: req.body.xMax,
    yMin: req.body.yMin,
    yMax: req.body.yMax,
    xC: req.body.xC,
    yC: req.body.yC,
    contours: req.body.contours,
    theme: req.body.theme,
    iterations: req.body.iterations,
    size: req.body.size,
    fractal: req.body.fractal,
    imagePath: imagePath,
    creator: req.userData.userId
  });
  Post.findById(req.params.id)
    .then(post => {
      if (post) {
        deleteImage(req, post);
      } else {
        console.log("Post not found during image deletion!");
      }
    })
    .then(() => {
      return Post.updateOne({ _id: req.params.id, creator: req.userData.userId }, updatedPost)
    })
    .then(result => {
      if (result.n > 0) {
        res.status(200).json({ message: "Update successful!" });
      } else {
        res.status(401).json({ message: "Not authorized!" });
      }
    })
    .catch(error => {
      res.status(500).json({
        message: "Couldn't update post!"
      });
    });
};

exports.getPosts = (req, res, next) => {
  const pageSize = +req.query.pagesize;
  const currentPage = +req.query.page;
  const fractal = +req.query.fractal;

  //TODO: Simplify the construction of queryFilter
  let queryFilter;
  if (req.userData != null && req.userData.userId != null)
  {
    if (fractal && fractal == 2)
    {
      queryFilter = { creator: req.userData.userId, fractal: fractal };
    }
    else if (fractal && fractal == 1)  // Required for backward compatibility with posts without fractal field
    {
      queryFilter = { creator: req.userData.userId, $or: [{fractal: fractal}, {fractal: null}] };
    }
    else
    {
      queryFilter = { creator: req.userData.userId };
    }
  }
  else if (fractal && fractal == 2)
  {
    queryFilter = { fractal: fractal };
  }
  else if (fractal && fractal == 1)  // Required for backward compatibility with posts without fractal field
  {
    queryFilter = { $or: [{fractal: fractal}, {fractal: null}] };
  }

  const postQuery = Post.find(queryFilter).sort( { '_id': -1 } );
  let fetchedPosts;
  if (pageSize && currentPage) {
    postQuery.skip(pageSize * (currentPage - 1)).limit(pageSize);
  }
  postQuery
    .then(documents => {
      fetchedPosts = documents;
      return Post.count(queryFilter);
    })
    .then(count => {
      res.status(200).json({
        message: "Posts fetched successfully!",
        posts: fetchedPosts,
        maxPosts: count
      });
    })
    .catch(error => {
      res.status(500).json({
        message: "Fetching posts failed!"
      });
    });
};

exports.getPost = (req, res, next) => {
  Post.findById(req.params.id)
    .then(post => {
      if (post) {
        res.status(200).json(post);
      } else {
        res.status(404).json({ message: "Post not found!" });
      }
    })
    .catch(error => {
      res.status(500).json({
        message: "Fetching post failed!"
      });
    });
};

exports.deletePost = (req, res, next) => {
  Post.findById(req.params.id)
    .then(post => {
      if (post) {
        deleteImage(req, post);
      } else {
        console.log("Post not found during image deletion!");
      }
    })
    .then(() => {
      return Post.deleteOne({ _id: req.params.id, creator: req.userData.userId })
    })
    .then(result => {
      console.log(result);
      if (result.n > 0) {
        res.status(200).json({ message: "Deletion successful!" });
      } else {
        res.status(401).json({ message: "Not authorized!" });
      }
    })
    .catch(error => {
      res.status(500).json({
        message: "Deleting posts failed!"
      });
    });
};


function deleteImage(req, post) {
  const imageFilename = path.basename(post.imagePath);
  const imageFilePath = path.join(imageStorageDirectory, imageFilename);
  if (fs.existsSync(imageFilePath)) {
    fs.unlinkSync(imageFilePath);
  }
}

function isValidColorTheme(theme) {
  return typeof theme === "string" && colorThemes.indexOf(theme) !== -1;
}

function generateMandelbrot(req) {
  var bit_accuracy = "64";
  if (Math.abs(req.body.xMax - req.body.xMin) < use_128bit_precision || Math.abs(req.body.yMax - req.body.yMin) < use_128bit_precision) {
    bit_accuracy = "128";
  }
  else if (Math.abs(req.body.xMax - req.body.xMin) < use_80bit_precision || Math.abs(req.body.yMax - req.body.yMin) < use_80bit_precision) {
    bit_accuracy = "80";
  }

  var mandelbrot_exe = "mandelbrot-" + bit_accuracy;
  if (isWin) {
    mandelbrot_exe += ".exe";
  }

  const mandelbrotPath = path.join(__dirname, "../mandelbrot", mandelbrot_exe);
  const outputPrefix = "post-" + process.pid + "-" + Date.now() + "-" + crypto.randomBytes(8).toString("hex");
  const rawCoordinateArgs = [
    req.body.xMin,
    req.body.xMax,
    req.body.yMin,
    req.body.yMax,
    req.body.fractal == "2" ? req.body.xC : "0.0",
    req.body.fractal == "2" ? req.body.yC : "0.0"
  ];
  const coordinateArgs = rawCoordinateArgs.map(formatCoordinateForCommand);
  const commandArgs = [
    "-c", String(req.body.contours),
    "-f", String(req.body.fractal),
    "-i", String(req.body.iterations),
    "-s", String(req.body.size),
    "-t", req.body.theme,
    "-o", outputPrefix,
    ...coordinateArgs
  ];
  const displayX = formatCoordinateRange(coordinateArgs[0], coordinateArgs[1]);
  const displayY = formatCoordinateRange(coordinateArgs[2], coordinateArgs[3]);
  const displayCoordinateArgs = [
    displayX.min,
    displayX.max,
    displayY.min,
    displayY.max,
    formatCoordinate(coordinateArgs[4]),
    formatCoordinate(coordinateArgs[5])
  ];
  console.log("RUNNING: " + mandelbrotPath + " " + commandArgs.slice(0, -6).join(" ") + " " + displayCoordinateArgs.join(" "));

  const imageFilename = outputPrefix + ".png";
  const imageFilePath = path.join(imageStorageDirectory, imageFilename);
  const generatedFiles = [".csv", ".plt", ".txt"].map(extension =>
    path.join(imageStorageDirectory, outputPrefix + extension)
  );
  let generatedImage = false;
  try {
    execFileSync(mandelbrotPath, commandArgs, { cwd: imageStorageDirectory });
    if (!fs.existsSync(imageFilePath)) {
      throw new Error("Mandelbrot renderer completed without creating its PNG output");
    }
    generatedImage = true;
  } finally {
    generatedFiles.forEach(file => {
      if (fs.existsSync(file)) {
        fs.unlinkSync(file);
      }
    });
    if (!generatedImage && fs.existsSync(imageFilePath)) {
      fs.unlinkSync(imageFilePath);
    }
  }

  const url = req.protocol + "://" + req.get("host");
  imagePath = url + "/images/" + imageFilename;

  return imagePath;
}
